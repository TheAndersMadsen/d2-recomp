/* d2r/kernel32_rsrc_adapters.c — KERNEL32 resource + local-memory family.
 * See include/d2r/kernel32_rsrc_adapters.h and docs/fleet/RSRC_LOCALALLOC.md.
 *
 * Resource walk: the three-level directory semantics (type -> name ->
 * language -> 16-byte data entry, all offsets relative to the START of
 * the resource directory, tree proven at open, hostile fan-outs capped)
 * are DERIVED FROM runtime/src/lng.c (glm2-lng-reader, wave 44, LANDED
 * and fixture-tested — see docs/fleet/LNG_READER.md). lng.c is read-only
 * for this lane and sharing a helper would have touched it, so the
 * minimal walk is copied here with the deltas this lane needs: find
 * matches ANY language (FindResource has no lang argument), named tree
 * levels match case-folded ANSI names, and type directories can be
 * enumerated by name. Layout-fact comments there remain authoritative.
 * This module's additions on top: FindResourceEx best-language queries
 * (exact LANGID -> neutral 0 -> first leaf) and custom string TYPEs —
 * a TYPE directory whose entry is a NAME matches by a folded ANSI
 * string exactly like the name level, for find and enumeration.
 *
 * Local memory: d2r_Local* sits on the process heap through the same
 * d2r_Heap* bodies the Global family uses (winshim.c). FIXED blocks are
 * GMEM-style identity handles; LMEM_MOVEABLE handles are small-integer
 * table tags (the classic handle-table pattern, house style per
 * kernel32_w_adapters.c snapshot tables). All Win32 error conventions
 * are applied here so the adapters stay pure marshaling.
 */
#include "d2r/kernel32_rsrc_adapters.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "d2r/cpu.h"
#include "d2r/winshim.h"

#define K32 "KERNEL32.dll"

/* ================================================================== */
/* Resource tree core (derived from lng.c — see the file comment)       */
/* ================================================================== */

static int rd16(const uint8_t *d, size_t len, size_t off, uint16_t *out) {
    if (off > len || len - off < 2) return -1;
    *out = (uint16_t)(d[off] | ((uint16_t)d[off + 1] << 8));
    return 0;
}

static int rd32(const uint8_t *d, size_t len, size_t off, uint32_t *out) {
    if (off > len || len - off < 4) return -1;
    *out = (uint32_t)d[off] |
           ((uint32_t)d[off + 1] << 8) |
           ((uint32_t)d[off + 2] << 16) |
           ((uint32_t)d[off + 3] << 24);
    return 0;
}

/* Raw-layout RVA -> file offset; a span must fit inside one region
 * (headers or one section's raw data) — lng.c/span_of semantics. */
static int span_of(const d2r_rsrc *t, uint32_t rva, uint32_t n, size_t *off) {
    if (rva < t->size_of_headers) {
        if (n > t->size_of_headers - rva || (size_t)rva + n > t->len)
            return 0;
        *off = rva;
        return 1;
    }
    for (uint32_t i = 0; i < t->nsections; i++) {
        uint32_t srva = t->sections[i].rva;
        uint32_t rsz  = t->sections[i].rawsize;
        if (rsz && rva >= srva && rva - srva < rsz) {
            uint32_t delta = rva - srva;
            size_t   o     = (size_t)t->sections[i].rawptr + delta;
            if (n > rsz - delta || o + n > t->len) return 0;
            *off = o;
            return 1;
        }
    }
    return 0;
}

/* Tree structures must live inside the declared resource extent. */
static int rsrc_span(const d2r_rsrc *t, uint32_t rva, uint32_t n) {
    return n <= t->rsrc_size && rva >= t->rsrc_rva &&
           rva - t->rsrc_rva <= t->rsrc_size - n;
}

#define RSRC_DIR_BYTES    16u  /* IMAGE_RESOURCE_DIRECTORY header          */
#define RSRC_ENTRY_BYTES   8u  /* IMAGE_RESOURCE_DIRECTORY_ENTRY           */
#define RSRC_DATA_BYTES   16u  /* IMAGE_RESOURCE_DATA_ENTRY                */
#define RSRC_MAX_DIRS   4096u  /* hostile fan-out budget (lng.c)           */
/* root(0) -> type dir(1) -> name dir(2) -> data entries; leaves hang
 * off depth-2 directories (verified layout fact, lng.c). */
#define RSRC_TREE_DEPTH 2
#define RSRC_NAME_HI 0x80000000u
#define RSRC_OFF_HI  0x80000000u
#define RSRC_ENUM_NO_LIMIT 0xFFFFFFFFu
/* Guest ANSI/UTF-16 name bound for the adapters (Win32 resource names
 * are limited to 255 chars + NUL in practice; we accept 256).         */
#define RSRC_GUEST_NAME_MAX 256u

const char *d2r_rsrc_errstr(int err) {
    switch (err) {
    case D2R_RSRC_OK:           return "ok";
    case D2R_RSRC_ERR_ARG:      return "bad argument";
    case D2R_RSRC_ERR_TRUNCATED: return "truncated image";
    case D2R_RSRC_ERR_BAD_IMAGE: return "not a PE32 image";
    case D2R_RSRC_ERR_NO_RESOURCE: return "no resource directory";
    case D2R_RSRC_ERR_BAD_OFFSET: return "resource offset out of range";
    case D2R_RSRC_ERR_BAD_TREE: return "malformed resource tree";
    case D2R_RSRC_ERR_NOT_FOUND: return "resource not found";
    default:                    return "unknown error";
    }
}

/* ---- PE32 header parse (open-time; lng.c parse_pe shape) ------------- */

#define RSRC_I386     0x014Cu
#define RSRC_PE32     0x010Bu
#define RSRC_DIR_RSRC 2u

static int parse_pe(d2r_rsrc *t) {
    const uint8_t *d = t->data;
    size_t         len = t->len;
    uint32_t       e_lfanew, coff, opt, nrva, dir_rva, dir_size, sect;
    uint16_t       machine, nsections, sizeopt, magic;

    if (len < 0x40) return D2R_RSRC_ERR_TRUNCATED;
    if (d[0] != 'M' || d[1] != 'Z') return D2R_RSRC_ERR_BAD_IMAGE;
    if (rd32(d, len, 0x3C, &e_lfanew)) return D2R_RSRC_ERR_TRUNCATED;
    coff = e_lfanew + 4;
    if (e_lfanew > len || coff > len || len - coff < 20)
        return D2R_RSRC_ERR_TRUNCATED;
    if (d[e_lfanew] != 'P' || d[e_lfanew + 1] != 'E' ||
        d[e_lfanew + 2] != 0 || d[e_lfanew + 3] != 0)
        return D2R_RSRC_ERR_BAD_IMAGE;

    if (rd16(d, len, coff + 0, &machine) ||
        rd16(d, len, coff + 2, &nsections) ||
        rd16(d, len, coff + 16, &sizeopt))
        return D2R_RSRC_ERR_TRUNCATED;
    if (machine != RSRC_I386) return D2R_RSRC_ERR_BAD_IMAGE;
    if (nsections > D2R_RSRC_MAX_SECTIONS) return D2R_RSRC_ERR_BAD_IMAGE;
    if (sizeopt < 96) return D2R_RSRC_ERR_BAD_IMAGE;
    opt = coff + 20;
    if ((uint64_t)opt + sizeopt > len) return D2R_RSRC_ERR_TRUNCATED;

    if (rd16(d, len, opt + 0, &magic)) return D2R_RSRC_ERR_TRUNCATED;
    if (magic != RSRC_PE32) return D2R_RSRC_ERR_BAD_IMAGE;
    if (rd32(d, len, opt + 60, &t->size_of_headers))
        return D2R_RSRC_ERR_TRUNCATED;
    if (t->size_of_headers == 0 || (size_t)t->size_of_headers > len)
        return D2R_RSRC_ERR_BAD_IMAGE;
    if (rd32(d, len, opt + 92, &nrva)) return D2R_RSRC_ERR_TRUNCATED;
    if (nrva <= RSRC_DIR_RSRC) return D2R_RSRC_ERR_NO_RESOURCE;
    if (96u + 8u * nrva > sizeopt) return D2R_RSRC_ERR_BAD_IMAGE;

    if (rd32(d, len, opt + 96 + 8 * RSRC_DIR_RSRC + 0, &dir_rva) ||
        rd32(d, len, opt + 96 + 8 * RSRC_DIR_RSRC + 4, &dir_size))
        return D2R_RSRC_ERR_TRUNCATED;
    if (dir_rva == 0) return D2R_RSRC_ERR_NO_RESOURCE;
    if (dir_size == 0) return D2R_RSRC_ERR_BAD_IMAGE;

    sect = opt + sizeopt;
    if ((uint64_t)sect + 40ull * nsections > len)
        return D2R_RSRC_ERR_TRUNCATED;
    t->nsections = nsections;
    for (uint32_t i = 0; i < nsections; i++) {
        uint32_t o = sect + 40 * i;
        if (rd32(d, len, o + 12, &t->sections[i].rva) ||
            rd32(d, len, o + 16, &t->sections[i].rawsize) ||
            rd32(d, len, o + 20, &t->sections[i].rawptr))
            return D2R_RSRC_ERR_TRUNCATED;
        /* Raw tails cut by the buffer end are tolerated (tbl's buffer-
         * wins policy, lng.c): only tree-referenced extents are proven. */
    }

    {
        size_t off;
        if (!span_of(t, dir_rva, dir_size, &off))
            return D2R_RSRC_ERR_BAD_IMAGE;
    }
    t->rsrc_rva  = dir_rva;
    t->rsrc_size = dir_size;
    return D2R_RSRC_OK;
}

/* ---- the walk --------------------------------------------------------- */

typedef enum {
    RW_COUNT,   /* validate the whole tree, count leaves (open)          */
    RW_AT,      /* stop at the want_index'th leaf                        */
    RW_FIND,    /* stop at the leaf matching the type+name query         */
    RW_ENUM,    /* record the NAME entries of one type directory         */
    RW_ENUM_TYPES, /* record the TYPE entries of the ROOT directory      */
} rsrc_walk_mode;

typedef struct {
    rsrc_walk_mode mode;
    uint32_t       want_index;
    /* find query: type/name are ID or case-folded ANSI (the *_ansi
     * pointer selects the string path); have_lang selects the Ex
     * best-language rule, 0 keeps FindResource's first-leaf rule.     */
    uint16_t       want_type;
    const char    *want_type_ansi;
    size_t         want_type_len;
    int            have_name_id;
    uint32_t       want_name_id;
    const char    *want_name_ansi;
    size_t         want_name_len;
    int            have_lang;
    uint16_t       want_lang;
    int            found;       /* best candidate so far                */
    int            found_pri;   /* its priority (2 exact, 1 neutral)    */
    /* enum output: record name #enum_want only, or all when NO_LIMIT   */
    uint32_t       enum_type;
    const char    *enum_type_ansi;
    size_t         enum_type_len;
    d2r_rsrc_name *enum_out;
    uint32_t       enum_cap;
    uint32_t       enum_want;
    /* RW_ENUM_TYPES output: the ROOT directory's entries, all (bulk)
     * or exactly #type_want                                              */
    d2r_rsrc_type *type_out;
    uint32_t       type_cap;
    uint32_t       type_want;
    uint32_t       type_index;
    uint32_t       dirs_seen;
    uint32_t       leaf_index;
    uint32_t       name_index;   /* enum: total names seen                */
    d2r_rsrc_entry *out;
    int            done;
} rsrc_walk;

typedef struct {
    uint32_t      id;
    int           is_id;
    const void   *utf16; /* named levels: borrowed UTF-16LE view          */
    uint16_t      cch;
} rsrc_lvl;

/* Case-fold equality: ASCII A-Z folds on both sides; the ANSI byte and
 * the UTF-16 code unit are equal when identical after the fold (the
 * UTF-16 side accepts code units <= 0xFF, i.e. Latin-1 range). */
static int ansi_fold(uint8_t c) {
    return (c >= 'A' && c <= 'Z') ? (int)c + 32 : (int)c;
}

static int name_eq_ansi(const void *utf16, uint16_t cch,
                        const char *ansi, size_t alen) {
    if (cch != alen) return 0;
    const uint8_t *u = utf16;
    for (size_t i = 0; i < alen; i++) {
        uint32_t unit = (uint32_t)u[2 * i] | ((uint32_t)u[2 * i + 1] << 8);
        if (unit > 0xFFu) return 0;
        if ((uint32_t)ansi_fold((uint8_t)(unit & 0xFFu)) !=
            (uint32_t)ansi_fold(ansi[i]))
            return 0;
    }
    return 1;
}

/* Fill a leaf result; returns 1 when the caller's query is satisfied. */
static int leaf_record(const d2r_rsrc *t, rsrc_walk *w, const rsrc_lvl *type,
                       const rsrc_lvl *name, const rsrc_lvl *lang,
                       uint32_t data_rva, uint32_t data_len,
                       uint32_t codepage) {
    d2r_rsrc_entry e;
    memset(&e, 0, sizeof e);
    e.type = (type && type->is_id) ? (uint16_t)type->id : 0;
    if (name && name->is_id) {
        e.name = name->id;
    } else if (name) {
        e.name_utf16 = name->utf16;
        e.name_cch   = name->cch;
    }
    e.lang = (lang && lang->is_id) ? (uint16_t)lang->id : 0;
    {
        size_t off = 0;
        if (!span_of(t, data_rva, data_len, &off)) return -1;
        e.data     = t->data + off;
        e.data_len = data_len;
    }
    e.codepage = codepage;

    switch (w->mode) {
    case RW_COUNT:
        w->leaf_index++;
        return 0;
    case RW_AT:
        if (w->leaf_index++ == w->want_index) {
            if (w->out) *w->out = e;
            return 1;
        }
        return 0;
    case RW_FIND:
    default: {
        int hit, pri;
        w->leaf_index++;
        if (w->want_type_ansi) {
            hit = type && !type->is_id && type->utf16 &&
                  name_eq_ansi(type->utf16, type->cch,
                               w->want_type_ansi, w->want_type_len);
        } else {
            hit = type && type->is_id && (uint16_t)type->id == w->want_type;
        }
        if (!hit) return 0;
        if (w->have_name_id) {
            hit = name && name->is_id && name->id == w->want_name_id;
        } else {
            hit = name && !name->is_id && name->utf16 &&
                  name_eq_ansi(name->utf16, name->cch,
                               w->want_name_ansi, w->want_name_len);
        }
        if (!hit) return 0;
        /* FindResourceEx best-language priority: exact LANGID beats
         * neutral (0) beats any other; the FIRST leaf at the best
         * priority seen so far is kept. Without a language filter the
         * first hit is final (FindResource's any-language rule).      */
        if (!w->have_lang) {
            pri = 2;                  /* any language: first wins        */
        } else if (e.lang == w->want_lang) {
            pri = 2;                  /* exact LANGID                    */
        } else if (e.lang == 0) {
            pri = 1;                  /* neutral language                */
        } else {
            pri = 0;                  /* wrong language                  */
        }
        if (w->found && pri <= w->found_pri) return 0;
        if (w->out) *w->out = e;
        w->found     = 1;
        w->found_pri = pri;
        return pri == 2;  /* exact/any-lang cannot improve — stop walk  */
    }
    }
}

static int walk_dir(const d2r_rsrc *t, rsrc_walk *w, uint32_t dir_rva,
                    int depth, const rsrc_lvl *type, const rsrc_lvl *name,
                    const rsrc_lvl *lang);

/* Visit one directory entry (lng.c visit_entry shape): descend into a
 * subdirectory or record a leaf. 0 = continue, 1 = query satisfied,
 * <0 = error code. In RW_ENUM the caller records name entries at the
 * name level (depth 1) without descending further. */
static int visit_entry(const d2r_rsrc *t, rsrc_walk *w, uint32_t e_name,
                       uint32_t e_off, int depth, const rsrc_lvl *type,
                       const rsrc_lvl *name, const rsrc_lvl *lang) {
    rsrc_lvl self;
    memset(&self, 0, sizeof self);
    if (e_name & RSRC_NAME_HI) {
        /* inline UTF-16 name: u16 cch then cch code units, .rsrc-relative */
        uint32_t str_rva = t->rsrc_rva + (e_name & ~RSRC_NAME_HI);
        uint16_t cch;
        size_t   off;
        if (!rsrc_span(t, str_rva, 2)) return D2R_RSRC_ERR_BAD_OFFSET;
        if (!span_of(t, str_rva, 2, &off)) return D2R_RSRC_ERR_BAD_OFFSET;
        if (rd16(t->data, t->len, off, &cch)) return D2R_RSRC_ERR_BAD_OFFSET;
        if (!rsrc_span(t, str_rva, 2u + 2u * cch))
            return D2R_RSRC_ERR_BAD_OFFSET;
        if (!span_of(t, str_rva, 2u + 2u * cch, &off))
            return D2R_RSRC_ERR_BAD_OFFSET;
        self.utf16 = t->data + off + 2;
        self.cch   = cch;
        self.is_id = 0;
    } else {
        self.id    = e_name;
        self.is_id = 1;
    }

    /* RW_ENUM_TYPES: the ROOT level (depth 0) — record every entry and
     * do not descend (the type identity IS the entry).                   */
    if (w->mode == RW_ENUM_TYPES && depth == 0) {
        uint32_t slot = w->type_index; /* bulk: slot == index             */
        if (w->type_want != RSRC_ENUM_NO_LIMIT) {
            if (w->type_index != w->type_want) {
                w->type_index++;
                return 0;
            }
            slot = 0;                  /* exact: one output               */
        }
        if (w->type_out && slot < w->type_cap) {
            w->type_out[slot].id    = self.is_id ? self.id : 0;
            w->type_out[slot].utf16 = self.is_id ? NULL : self.utf16;
            w->type_out[slot].cch   = self.is_id ? 0 : self.cch;
        }
        w->type_index++;
        return 0;
    }

    /* RW_ENUM: the NAME level of the wanted type dir — record, no descend.
     * The type dir is picked by ID or by its case-folded NAME (custom
     * string types). enum_want == RSRC_ENUM_NO_LIMIT: record every name
     * (up to cap); otherwise record exactly name #enum_want
     * (d2r_rsrc_name_at / d2r_rsrc_name_at_named).                     */
    if (w->mode == RW_ENUM && depth == 1 && type) {
        int type_hit;
        if (w->enum_type_ansi) {
            type_hit = !type->is_id && type->utf16 &&
                       name_eq_ansi(type->utf16, type->cch,
                                    w->enum_type_ansi, w->enum_type_len);
        } else {
            type_hit = type->is_id && (uint16_t)type->id == w->enum_type;
        }
        if (type_hit) {
            uint32_t slot = w->name_index; /* bulk: slot == index        */
            if (w->enum_want != RSRC_ENUM_NO_LIMIT) {
                if (w->name_index != w->enum_want) {
                    w->name_index++;
                    return 0;
                }
                slot = 0;                  /* exact: one output          */
            }
            if (w->enum_out && slot < w->enum_cap) {
                w->enum_out[slot].id    = self.is_id ? self.id : 0;
                w->enum_out[slot].utf16 = self.is_id ? NULL : self.utf16;
                w->enum_out[slot].cch   = self.is_id ? 0 : self.cch;
            }
            w->name_index++;
            return 0;
        }
    }

    if (e_off & RSRC_OFF_HI) {
        /* subdirectory; offsets are relative to the .rsrc start */
        uint32_t child = t->rsrc_rva + (e_off & ~RSRC_OFF_HI);
        if (depth >= RSRC_TREE_DEPTH) return D2R_RSRC_ERR_BAD_TREE;
        if (!rsrc_span(t, child, RSRC_DIR_BYTES))
            return D2R_RSRC_ERR_BAD_OFFSET;
        return walk_dir(t, w, child, depth + 1,
                        depth == 0 ? &self : type,
                        depth == 1 ? &self : name,
                        depth == 2 ? &self : lang);
    }

    /* data entry: the leaf's 16-byte descriptor, again .rsrc-relative */
    {
        uint32_t de   = t->rsrc_rva + e_off;
        uint32_t drva, dsize, cp;
        size_t   off;
        int      hit;
        if (depth != RSRC_TREE_DEPTH) return D2R_RSRC_ERR_BAD_TREE;
        if (!rsrc_span(t, de, RSRC_DATA_BYTES))
            return D2R_RSRC_ERR_BAD_OFFSET;
        if (!span_of(t, de, RSRC_DATA_BYTES, &off))
            return D2R_RSRC_ERR_BAD_OFFSET;
        if (rd32(t->data, t->len, off + 0, &drva) ||
            rd32(t->data, t->len, off + 4, &dsize) ||
            rd32(t->data, t->len, off + 8, &cp))
            return D2R_RSRC_ERR_BAD_OFFSET;
        hit = leaf_record(t, w, type, name, &self, drva, dsize, cp);
        if (hit < 0) return D2R_RSRC_ERR_BAD_OFFSET;
        return hit;
    }
}

static int walk_dir(const d2r_rsrc *t, rsrc_walk *w, uint32_t dir_rva,
                    int depth, const rsrc_lvl *type, const rsrc_lvl *name,
                    const rsrc_lvl *lang) {
    uint16_t nname, nid;
    size_t   off;
    uint32_t n, span;

    if (++w->dirs_seen > RSRC_MAX_DIRS) return D2R_RSRC_ERR_BAD_TREE;
    if (!rsrc_span(t, dir_rva, RSRC_DIR_BYTES))
        return D2R_RSRC_ERR_BAD_OFFSET;
    if (!span_of(t, dir_rva, RSRC_DIR_BYTES, &off))
        return D2R_RSRC_ERR_BAD_OFFSET;
    if (rd16(t->data, t->len, off + 12, &nname) ||
        rd16(t->data, t->len, off + 14, &nid))
        return D2R_RSRC_ERR_BAD_OFFSET;

    n = (uint32_t)nname + nid;
    span = RSRC_DIR_BYTES + RSRC_ENTRY_BYTES * n;
    if (!rsrc_span(t, dir_rva, span)) return D2R_RSRC_ERR_BAD_OFFSET;
    if (!span_of(t, dir_rva, span, &off)) return D2R_RSRC_ERR_BAD_OFFSET;

    for (uint32_t i = 0; i < n; i++) {
        uint32_t e_name, e_off;
        int      rc;
        size_t   eo = off + RSRC_DIR_BYTES + RSRC_ENTRY_BYTES * i;
        if (rd32(t->data, t->len, eo + 0, &e_name) ||
            rd32(t->data, t->len, eo + 4, &e_off))
            return D2R_RSRC_ERR_BAD_OFFSET;
        rc = visit_entry(t, w, e_name, e_off, depth, type, name, lang);
        if (rc) return rc;
    }
    return 0;
}

static int walk_all(const d2r_rsrc *t, rsrc_walk *w) {
    rsrc_lvl none;
    memset(&none, 0, sizeof none);
    return walk_dir(t, w, t->rsrc_rva, 0, &none, &none, &none);
}

/* ---- public core API --------------------------------------------------- */

int d2r_rsrc_open(d2r_rsrc *t, const void *bytes, size_t len) {
    rsrc_walk w;
    int      rc;

    if (t) memset(t, 0, sizeof *t);
    if (!t || !bytes || len == 0) return D2R_RSRC_ERR_ARG;
    t->data = bytes;
    t->len  = len;

    rc = parse_pe(t);
    if (rc != D2R_RSRC_OK) {
        memset(t, 0, sizeof *t);
        return rc;
    }

    memset(&w, 0, sizeof w);
    w.mode = RW_COUNT;
    rc = walk_all(t, &w);
    if (rc != D2R_RSRC_OK) {
        memset(t, 0, sizeof *t);
        return rc;
    }
    t->leaf_count = w.leaf_index;
    return D2R_RSRC_OK;
}

uint32_t d2r_rsrc_count(const d2r_rsrc *t) {
    return t ? t->leaf_count : 0;
}

static int query_common(const d2r_rsrc *t, rsrc_walk *w) {
    int rc = walk_all(t, w);
    if (rc > 0) return D2R_RSRC_OK; /* query satisfied */
    if (rc < 0) return rc;          /* error code */
    /* an Ex query can exhaust the tree with a lower-priority (but real)
     * candidate in hand: the neutral/first fallback of the best-match */
    if (w->mode == RW_FIND && w->found) return D2R_RSRC_OK;
    return D2R_RSRC_ERR_NOT_FOUND;
}

int d2r_rsrc_at(const d2r_rsrc *t, uint32_t index, d2r_rsrc_entry *out) {
    rsrc_walk w;
    if (t && index >= t->leaf_count) return D2R_RSRC_ERR_NOT_FOUND;
    if (!t || !t->data) return D2R_RSRC_ERR_ARG;
    memset(&w, 0, sizeof w);
    w.mode       = RW_AT;
    w.want_index = index;
    w.out        = out;
    return query_common(t, &w);
}

int d2r_rsrc_find(const d2r_rsrc *t, uint32_t type_id, uint32_t name_id,
                  d2r_rsrc_entry *out) {
    d2r_rsrc_query q;
    memset(&q, 0, sizeof q);
    q.type_id = type_id;
    q.name_id = name_id;
    return d2r_rsrc_find_q(t, &q, out);
}

int d2r_rsrc_find_named(const d2r_rsrc *t, uint32_t type_id,
                        const char *name_ansi, d2r_rsrc_entry *out) {
    d2r_rsrc_query q;
    if (!name_ansi) return D2R_RSRC_ERR_ARG;
    memset(&q, 0, sizeof q);
    q.type_id   = type_id;
    q.name_ansi = name_ansi;
    return d2r_rsrc_find_q(t, &q, out);
}

int d2r_rsrc_find_q(const d2r_rsrc *t, const d2r_rsrc_query *q,
                    d2r_rsrc_entry *out) {
    rsrc_walk w;
    if (!t || !t->data || !q) return D2R_RSRC_ERR_ARG;
    memset(&w, 0, sizeof w);
    w.mode           = RW_FIND;
    w.want_type      = (uint16_t)q->type_id;
    w.want_type_ansi = q->type_ansi;
    w.want_type_len  = q->type_ansi ? strlen(q->type_ansi) : 0;
    w.have_name_id   = q->name_ansi == NULL;
    w.want_name_id   = q->name_id;
    w.want_name_ansi = q->name_ansi;
    w.want_name_len  = q->name_ansi ? strlen(q->name_ansi) : 0;
    w.have_lang      = q->have_lang;
    w.want_lang      = q->lang;
    w.out            = out;
    return query_common(t, &w);
}

int d2r_rsrc_name_at(const d2r_rsrc *t, uint32_t type_id, uint32_t index,
                     d2r_rsrc_name *out) {
    rsrc_walk    w;
    d2r_rsrc_name tmp;
    if (!t || !t->data) return D2R_RSRC_ERR_ARG;
    if (index >= d2r_rsrc_names_of_type(t, type_id, NULL, 0))
        return D2R_RSRC_ERR_NOT_FOUND;
    memset(&w, 0, sizeof w);
    w.mode      = RW_ENUM;
    w.enum_type = type_id;
    w.enum_out  = &tmp;
    w.enum_cap  = 1;
    w.enum_want = index;
    (void)query_common(t, &w);
    if (out) *out = tmp;
    return D2R_RSRC_OK;
}

uint32_t d2r_rsrc_names_of_type(const d2r_rsrc *t, uint32_t type_id,
                                d2r_rsrc_name *out, uint32_t cap) {
    rsrc_walk w;
    if (!t || !t->data) return 0;
    memset(&w, 0, sizeof w);
    w.mode      = RW_ENUM;
    w.enum_type = type_id;
    w.enum_out  = out;
    w.enum_cap  = out ? cap : 0;
    w.enum_want = RSRC_ENUM_NO_LIMIT;
    (void)walk_all(t, &w);
    return w.name_index;
}

uint32_t d2r_rsrc_names_of_type_named(const d2r_rsrc *t,
                                      const char *type_ansi,
                                      d2r_rsrc_name *out, uint32_t cap) {
    rsrc_walk w;
    if (!t || !t->data || !type_ansi) return 0;
    memset(&w, 0, sizeof w);
    w.mode           = RW_ENUM;
    w.enum_type_ansi = type_ansi;
    w.enum_type_len  = strlen(type_ansi);
    w.enum_out       = out;
    w.enum_cap       = out ? cap : 0;
    w.enum_want      = RSRC_ENUM_NO_LIMIT;
    (void)walk_all(t, &w);
    return w.name_index;
}

int d2r_rsrc_name_at_named(const d2r_rsrc *t, const char *type_ansi,
                           uint32_t index, d2r_rsrc_name *out) {
    rsrc_walk    w;
    d2r_rsrc_name tmp;
    if (!t || !t->data || !type_ansi) return D2R_RSRC_ERR_ARG;
    if (index >= d2r_rsrc_names_of_type_named(t, type_ansi, NULL, 0))
        return D2R_RSRC_ERR_NOT_FOUND;
    memset(&w, 0, sizeof w);
    w.mode           = RW_ENUM;
    w.enum_type_ansi = type_ansi;
    w.enum_type_len  = strlen(type_ansi);
    w.enum_out       = &tmp;
    w.enum_cap       = 1;
    w.enum_want      = index;
    (void)query_common(t, &w);
    if (out) *out = tmp;
    return D2R_RSRC_OK;
}

/* Type enumeration (EnumResourceTypes core): the ROOT directory's
 * entries in directory order, IDs and custom string types alike. */
uint32_t d2r_rsrc_types(const d2r_rsrc *t, d2r_rsrc_type *out, uint32_t cap) {
    rsrc_walk w;
    if (!t || !t->data) return 0;
    memset(&w, 0, sizeof w);
    w.mode      = RW_ENUM_TYPES;
    w.type_out  = out;
    w.type_cap  = out ? cap : 0;
    w.type_want = RSRC_ENUM_NO_LIMIT;
    (void)walk_all(t, &w);
    return w.type_index;
}

int d2r_rsrc_type_at(const d2r_rsrc *t, uint32_t index, d2r_rsrc_type *out) {
    rsrc_walk    w;
    d2r_rsrc_type tmp;
    if (!t || !t->data) return D2R_RSRC_ERR_ARG;
    if (index >= d2r_rsrc_types(t, NULL, 0))
        return D2R_RSRC_ERR_NOT_FOUND;
    memset(&w, 0, sizeof w);
    w.mode      = RW_ENUM_TYPES;
    w.type_out  = &tmp;
    w.type_cap  = 1;
    w.type_want = index;
    (void)walk_all(t, &w);
    if (out) *out = tmp;
    return D2R_RSRC_OK;
}

/* ================================================================== */
/* Local memory (LMEM_FIXED identity handles + movable handle table)    */
/* ================================================================== */

typedef struct {
    int      in_use;
    uint32_t ptr;        /* guest linear address, 0 while discarded       */
    uint32_t size;       /* logical size (HeapSize of the live block)     */
    uint32_t flags;      /* allocation flags (LMEM_*)                     */
    uint32_t lock_count;
    int      discarded;
} local_slot;

static pthread_mutex_t g_local_mu = PTHREAD_MUTEX_INITIALIZER;
static local_slot g_local[D2R_LOCAL_MAX_SLOTS];

static pthread_mutex_t g_rsrc_mu = PTHREAD_MUTEX_INITIALIZER;

/* --- module registry ------------------------------------------------- */

typedef struct {
    uint32_t    handle;
    const void *bytes;
    size_t      len;
} rsrc_module;

static rsrc_module g_modules[D2R_RSRC_MAX_MODULES];

int d2r_rsrc_set_module(uint32_t hmodule, const void *bytes, size_t len) {
    if (hmodule == 0 || (bytes == NULL && len != 0)) return -1;
    pthread_mutex_lock(&g_rsrc_mu);
    for (uint32_t i = 0; i < D2R_RSRC_MAX_MODULES; i++) {
        if (g_modules[i].handle == hmodule) {
            g_modules[i].bytes = bytes;
            g_modules[i].len   = bytes ? len : 0;
            pthread_mutex_unlock(&g_rsrc_mu);
            return 0;
        }
    }
    if (bytes) {
        for (uint32_t i = 0; i < D2R_RSRC_MAX_MODULES; i++) {
            if (g_modules[i].handle == 0 && g_modules[i].bytes == NULL) {
                g_modules[i].handle = hmodule;
                g_modules[i].bytes  = bytes;
                g_modules[i].len    = len;
                pthread_mutex_unlock(&g_rsrc_mu);
                return 0;
            }
        }
    }
    pthread_mutex_unlock(&g_rsrc_mu);
    return -1;
}

static const rsrc_module *module_lookup(uint32_t hmodule) {
    for (uint32_t i = 0; i < D2R_RSRC_MAX_MODULES; i++)
        if (g_modules[i].handle == hmodule && g_modules[i].bytes)
            return &g_modules[i];
    return NULL;
}

/* --- movable slot helpers (g_local_mu held) --------------------------- */

static local_slot *slot_by_handle(uint32_t hmem) {
    if ((hmem & ~0xFFFFu) != D2R_LOCAL_HANDLE_BASE) return NULL;
    {
        uint32_t s = hmem & 0xFFFFu;
        if (s >= D2R_LOCAL_MAX_SLOTS || !g_local[s].in_use) return NULL;
        return &g_local[s];
    }
}

static uint32_t slot_alloc_index(void) {
    for (uint32_t i = 0; i < D2R_LOCAL_MAX_SLOTS; i++)
        if (!g_local[i].in_use) {
            g_local[i].in_use = 1;
            return i;
        }
    return 0xFFFFFFFFu;
}

/* --- the family -------------------------------------------------------- */

/* LocalAlloc(uFlags, dwBytes). INVALID_PARAMETER for flags outside
 * LMEM_VALID_FLAGS; NOT_ENOUGH_MEMORY on allocation failure. A movable
 * zero-byte allocation yields a DISCARDED object with a valid handle
 * (Win32: "the return value is a handle to a discarded object"). */
uint32_t d2r_LocalAlloc(d2r_memory *mem, uint32_t flags, uint32_t bytes) {
    uint32_t heap, block;
    if (!mem || (flags & ~D2R_LMEM_VALID_FLAGS)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    heap = d2r_GetProcessHeap(mem);
    if (!heap) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    if (flags & D2R_LMEM_MOVEABLE) {
        uint32_t h = 0;
        pthread_mutex_lock(&g_local_mu);
        {
            uint32_t s = slot_alloc_index();
            if (s == 0xFFFFFFFFu) {
                pthread_mutex_unlock(&g_local_mu);
                d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
                return 0;
            }
            if (bytes == 0) {
                g_local[s].ptr        = 0;
                g_local[s].size       = 0;
                g_local[s].flags      = flags;
                g_local[s].lock_count = 0;
                g_local[s].discarded  = 1;
            } else {
                block = d2r_HeapAlloc(mem, heap,
                                      (flags & D2R_LMEM_ZEROINIT)
                                          ? D2R_HEAP_ZERO_MEMORY : 0,
                                      bytes);
                if (!block) {
                    g_local[s].in_use = 0;
                    pthread_mutex_unlock(&g_local_mu);
                    d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
                    return 0;
                }
                g_local[s].ptr        = block;
                g_local[s].size       = d2r_HeapSize(mem, heap, 0, block);
                g_local[s].flags      = flags;
                g_local[s].lock_count = 0;
                g_local[s].discarded  = 0;
            }
            h = D2R_LOCAL_HANDLE_BASE | s;
        }
        pthread_mutex_unlock(&g_local_mu);
        return h;
    }

    block = d2r_HeapAlloc(mem, heap,
                          (flags & D2R_LMEM_ZEROINIT)
                              ? D2R_HEAP_ZERO_MEMORY : 0,
                          bytes);
    if (!block) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    return block;
}

/* LocalFree(hMem). NULL is a successful no-op (memory-lane Global
 * precedent). Failure returns hMem + ERROR_INVALID_HANDLE. */
uint32_t d2r_LocalFree(d2r_memory *mem, uint32_t hmem) {
    if (!mem) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return hmem;
    }
    if (hmem == 0) return 0;
    if ((hmem & ~0xFFFFu) == D2R_LOCAL_HANDLE_BASE) {
        pthread_mutex_lock(&g_local_mu);
        {
            local_slot *s = slot_by_handle(hmem);
            if (!s) {
                pthread_mutex_unlock(&g_local_mu);
                d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
                return hmem;
            }
            if (s->ptr && !d2r_HeapFree(mem, d2r_GetProcessHeap(mem), 0,
                                        s->ptr)) {
                pthread_mutex_unlock(&g_local_mu);
                d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
                return hmem;
            }
            s->ptr = 0;
            s->in_use = 0;
        }
        pthread_mutex_unlock(&g_local_mu);
        return 0;
    }
    if (!d2r_HeapFree(mem, d2r_GetProcessHeap(mem), 0, hmem)) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return hmem;
    }
    return 0;
}

/* LocalReAlloc(hMem, dwBytes, uFlags). LMEM_MODIFY converts FIXED ->
 * MOVEABLE only (Win32 restriction); movable -> fixed is rejected with
 * INVALID_PARAMETER. Reallocating a movable block to 0 bytes discards
 * it (Win32-documented); the handle stays valid. */
uint32_t d2r_LocalReAlloc(d2r_memory *mem, uint32_t hmem, uint32_t bytes,
                          uint32_t flags) {
    uint32_t heap;
    if (!mem || (flags & ~D2R_LMEM_VALID_REALLOC_FLAGS)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (hmem == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    heap = d2r_GetProcessHeap(mem);

    if ((hmem & ~0xFFFFu) == D2R_LOCAL_HANDLE_BASE) {
        pthread_mutex_lock(&g_local_mu);
        {
            local_slot *s = slot_by_handle(hmem);
            uint32_t zero = (flags & D2R_LMEM_ZEROINIT)
                                ? D2R_HEAP_ZERO_MEMORY : 0;
            if (!s) {
                pthread_mutex_unlock(&g_local_mu);
                d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
                return 0;
            }
            if (flags & D2R_LMEM_MODIFY) {
                if (!(flags & D2R_LMEM_MOVEABLE)) {
                    /* MODIFY without MOVEABLE on a movable handle would
                     * mean movable -> fixed: not convertible (Win32)   */
                    pthread_mutex_unlock(&g_local_mu);
                    d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                    return 0;
                }
                /* MODIFY|MOVEABLE on movable: attributes unchanged     */
                pthread_mutex_unlock(&g_local_mu);
                return hmem;
            }
            if (bytes == 0) {
                if (s->ptr) d2r_HeapFree(mem, heap, 0, s->ptr);
                s->ptr       = 0;
                s->size      = 0;
                s->discarded = 1;
                pthread_mutex_unlock(&g_local_mu);
                return hmem;
            }
            {
                uint32_t fresh;
                if (s->discarded) {
                    fresh = d2r_HeapAlloc(mem, heap, zero, bytes);
                } else {
                    fresh = d2r_HeapReAlloc(mem, heap, zero, s->ptr, bytes);
                }
                if (!fresh) {
                    pthread_mutex_unlock(&g_local_mu);
                    d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
                    return 0;
                }
                s->ptr       = fresh;
                s->size      = d2r_HeapSize(mem, heap, 0, fresh);
                s->discarded = 0;
            }
        }
        pthread_mutex_unlock(&g_local_mu);
        return hmem;
    }

    /* fixed block */
    if (flags & D2R_LMEM_MODIFY) {
        /* fixed -> movable: wrap the live block in a handle */
        uint32_t size = d2r_HeapSize(mem, heap, 0, hmem);
        uint32_t h    = 0;
        if (size == 0xFFFFFFFFu) {
            d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
            return 0;
        }
        pthread_mutex_lock(&g_local_mu);
        {
            uint32_t s = slot_alloc_index();
            if (s == 0xFFFFFFFFu) {
                pthread_mutex_unlock(&g_local_mu);
                d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
                return 0;
            }
            g_local[s].ptr        = hmem;
            g_local[s].size       = size;
            g_local[s].flags      = D2R_LMEM_MOVEABLE |
                                    (flags & D2R_LMEM_ZEROINIT);
            g_local[s].lock_count = 0;
            g_local[s].discarded  = 0;
            h = D2R_LOCAL_HANDLE_BASE | s;
        }
        pthread_mutex_unlock(&g_local_mu);
        return h;
    }
    {
        uint32_t fresh = d2r_HeapReAlloc(mem, heap,
                                         (flags & D2R_LMEM_ZEROINIT)
                                             ? D2R_HEAP_ZERO_MEMORY : 0,
                                         hmem, bytes);
        if (!fresh) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        return fresh;
    }
}

uint32_t d2r_LocalSize(d2r_memory *mem, uint32_t hmem) {
    if (!mem) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if ((hmem & ~0xFFFFu) == D2R_LOCAL_HANDLE_BASE) {
        uint32_t rc;
        pthread_mutex_lock(&g_local_mu);
        {
            local_slot *s = slot_by_handle(hmem);
            if (!s) {
                pthread_mutex_unlock(&g_local_mu);
                d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
                return 0;
            }
            rc = s->discarded ? 0 : s->size;
        }
        pthread_mutex_unlock(&g_local_mu);
        return rc;
    }
    {
        uint32_t rc = d2r_HeapSize(mem, d2r_GetProcessHeap(mem), 0, hmem);
        if (rc == 0xFFFFFFFFu) {
            d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
            return 0;
        }
        return rc;
    }
}

/* LocalLock: fixed -> identity pointer; movable -> pointer + lock count;
 * discarded -> NULL + ERROR_DISCARDED; invalid -> NULL + INVALID_HANDLE. */
uint32_t d2r_LocalLock(d2r_memory *mem, uint32_t hmem) {
    if ((hmem & ~0xFFFFu) != D2R_LOCAL_HANDLE_BASE)
        return hmem; /* fixed: no validation, Win32 identity (doc) */
    if (!mem) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    pthread_mutex_lock(&g_local_mu);
    {
        local_slot *s = slot_by_handle(hmem);
        if (!s) {
            pthread_mutex_unlock(&g_local_mu);
            d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
            return 0;
        }
        if (s->discarded) {
            pthread_mutex_unlock(&g_local_mu);
            d2r_SetLastError(D2R_ERROR_DISCARDED);
            return 0;
        }
        s->lock_count++;
    }
    pthread_mutex_unlock(&g_local_mu);
    {
        local_slot *s = slot_by_handle(hmem);
        return s ? s->ptr : 0;
    }
}

/* LocalUnlock: fixed -> 1 (Win32: always TRUE for fixed). Movable: 1
 * while still locked, 0 when the count reaches zero (ERROR_SUCCESS) or
 * when it was already zero (ERROR_NOT_LOCKED). */
uint32_t d2r_LocalUnlock(d2r_memory *mem, uint32_t hmem) {
    (void)mem;
    if ((hmem & ~0xFFFFu) != D2R_LOCAL_HANDLE_BASE)
        return 1; /* fixed: Win32 TRUE */
    pthread_mutex_lock(&g_local_mu);
    {
        local_slot *s = slot_by_handle(hmem);
        if (!s) {
            pthread_mutex_unlock(&g_local_mu);
            d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
            return 0;
        }
        if (s->lock_count == 0) {
            pthread_mutex_unlock(&g_local_mu);
            d2r_SetLastError(D2R_ERROR_NOT_LOCKED);
            return 0;
        }
        s->lock_count--;
        if (s->lock_count == 0) {
            pthread_mutex_unlock(&g_local_mu);
            d2r_SetLastError(D2R_ERROR_SUCCESS);
            return 0;
        }
    }
    pthread_mutex_unlock(&g_local_mu);
    return 1;
}

/* LocalDiscard(HLOCAL): minwinbase.h defines it as the macro
 * LocalReAlloc(hMem, 0, LMEM_MOVEABLE). Only MOVABLE objects discard —
 * "memory allocated with the LMEM_FIXED flag cannot be discarded": the
 * block is freed, the slot enters the LMEM_DISCARDED state and the
 * HANDLE stays valid (LocalSize -> 0, LocalLock -> NULL +
 * ERROR_DISCARDED, LocalReAlloc re-materializes zeroed). Discarding a
 * locked object fails ("the lock count of the memory object must be
 * zero") with INVALID_PARAMETER like Wine's LocalReAlloc; a fixed or
 * otherwise unhandleable block also fails with INVALID_PARAMETER and
 * stays untouched. Discarding an already-discarded object is a success
 * no-op returning the same handle. */
uint32_t d2r_LocalDiscard(d2r_memory *mem, uint32_t hmem) {
    if (!mem) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (hmem == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if ((hmem & ~0xFFFFu) != D2R_LOCAL_HANDLE_BASE) {
        /* fixed: LMEM_FIXED memory cannot be discarded; the block and
         * its pointer handle stay untouched */
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    pthread_mutex_lock(&g_local_mu);
    {
        local_slot *s = slot_by_handle(hmem);
        if (!s) {
            pthread_mutex_unlock(&g_local_mu);
            d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
            return 0;
        }
        if (s->lock_count != 0) {
            pthread_mutex_unlock(&g_local_mu);
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        if (s->ptr) d2r_HeapFree(mem, d2r_GetProcessHeap(mem), 0, s->ptr);
        s->ptr       = 0;
        s->size      = 0;
        s->discarded = 1;
    }
    pthread_mutex_unlock(&g_local_mu);
    return hmem;
}

/* ================================================================== */
/* HRSRC table + guest adapters                                         */
/* ================================================================== */

typedef struct {
    int            in_use;
    uint32_t       module;
    uint16_t       type;       /* type ID; 0 when the type is named      */
    int            type_is_id;
    uint64_t       type_key;   /* FNV-1a fold of the type name, else 0   */
    int            name_is_id;
    uint32_t       name_id;
    uint64_t       name_key;   /* FNV-1a fold of the ANSI name, else 0    */
    const uint8_t *data;       /* borrowed view into the module bytes     */
    uint32_t       len;
    uint16_t       lang;
    uint32_t       hglobal;    /* LoadResource's arena copy, 0 until then */
} hrsrc_slot;

static hrsrc_slot g_hrsrc[D2R_RSRC_MAX_HRSRC];

static uint64_t fnv1a(const uint8_t *b, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) {
        h ^= b[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

static hrsrc_slot *hrsrc_by_handle(uint32_t hrsrd) {
    if ((hrsrd & ~0xFFFFu) != D2R_RSRC_HRSRC_BASE) return NULL;
    {
        uint32_t s = hrsrd & 0xFFFFu;
        if (s >= D2R_RSRC_MAX_HRSRC || !g_hrsrc[s].in_use) return NULL;
        return &g_hrsrc[s];
    }
}

/* Case-folded FNV key for one ANSI name (type or name level). */
static uint64_t fold_key(const char *ansi, size_t alen) {
    char folded[RSRC_GUEST_NAME_MAX];
    if (alen > RSRC_GUEST_NAME_MAX) alen = RSRC_GUEST_NAME_MAX;
    for (size_t i = 0; i < alen; i++)
        folded[i] = (char)ansi_fold((uint8_t)ansi[i]);
    return fnv1a((const uint8_t *)folded, alen);
}

static uint32_t hrsrc_mint(const d2r_rsrc_entry *e, uint32_t module,
                           int type_is_id, uint32_t type_id,
                           const char *type_ansi,
                           int name_is_id, uint32_t name_id,
                           const char *ansi, size_t alen) {
    /* the reuse key is CASE-FOLDED so FindResourceA("Table"),
     * FindResourceA("TABLE") and FindResourceW(L"Table") all resolve to
     * one HRSRC, like Win32's internal string-table keyed lookup; the
     * TYPE level joins the key the same way so custom string types and
     * ID types never collide, and LANGID is part of the key because
     * Ex queries for different languages address different leaves     */
    uint64_t type_key = type_ansi ? fold_key(type_ansi, strlen(type_ansi))
                                  : 0;
    uint64_t name_key = ansi ? fold_key(ansi, alen) : 0;
    for (uint32_t i = 0; i < D2R_RSRC_MAX_HRSRC; i++) {
        hrsrc_slot *s = &g_hrsrc[i];
        if (!s->in_use || s->module != module || s->lang != e->lang)
            continue;
        if (s->type_is_id != type_is_id) continue;
        if (type_is_id ? s->type != (uint16_t)type_id
                       : s->type_key != type_key)
            continue;
        if (name_is_id != s->name_is_id) continue;
        if (name_is_id ? s->name_id == name_id : s->name_key == name_key)
            return D2R_RSRC_HRSRC_BASE | i;
    }
    for (uint32_t i = 0; i < D2R_RSRC_MAX_HRSRC; i++) {
        hrsrc_slot *s = &g_hrsrc[i];
        if (!s->in_use) {
            memset(s, 0, sizeof *s);
            s->in_use     = 1;
            s->module     = module;
            s->type       = type_is_id ? (uint16_t)type_id : 0;
            s->type_is_id = type_is_id;
            s->type_key   = type_key;
            s->name_is_id = name_is_id;
            s->name_id    = name_id;
            s->name_key   = name_key;
            s->data       = e->data;
            s->len        = e->data_len;
            s->lang       = e->lang;
            return D2R_RSRC_HRSRC_BASE | i;
        }
    }
    return 0;
}

/* Resolve an HMODULE argument: 0 means the main image. NULL = unknown. */
static const rsrc_module *resolve_module(d2r_memory *mem, uint32_t hmodule) {
    (void)mem;
    if (hmodule == 0) hmodule = D2R_MODULE_HANDLE;
    return module_lookup(hmodule);
}

/* Guest ANSI string (type/name): bounded NUL scan (RSRC_GUEST_NAME_MAX
 * cap). Returns 0 on success. MAKEINTRESOURCE values (< 0x10000) are
 * never strings. */

static int read_guest_ansi(d2r_memory *mem, uint32_t addr, char out[],
                           uint32_t *len_out) {
    if (addr == 0) return -1;
    for (uint32_t i = 0; i < RSRC_GUEST_NAME_MAX; i++) {
        const uint8_t *p = d2r_mem_host_ptr(mem, addr + i, 1);
        if (!p) return -1;
        out[i] = (char)*p;
        if (*p == 0) {
            *len_out = i;
            return 0;
        }
    }
    return -1; /* unterminated within the cap */
}

static int read_guest_utf16(d2r_memory *mem, uint32_t addr, uint16_t out[],
                            uint32_t *len_out) {
    if (addr == 0) return -1;
    for (uint32_t i = 0; i < RSRC_GUEST_NAME_MAX; i++) {
        const uint8_t *p = d2r_mem_host_ptr(mem, addr + 2u * i, 2);
        if (!p) return -1;
        out[i] = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
        if (out[i] == 0) {
            *len_out = i;
            return 0;
        }
    }
    return -1;
}

/* MAKEINTRESOURCE detection: resource IDs are WORDs; guest pointers are
 * never below 0x10000 (the loader's floor is far above it). */
static int is_makeint(uint32_t v) {
    return v != 0 && v < 0x10000u;
}

/* FindResourceA/W (ex == 0) and FindResourceExA/W (ex == 1) share this
 * body; wide only changes how the guest strings are read. The Ex shape
 * is (HMODULE, lpType, lpName, WORD lang) — TYPE before NAME — and
 * selects a leaf best-match: exact LANGID, then neutral (0), then the
 * first leaf in directory order. lpType may be MAKEINTRESOURCE or a
 * guest string (custom types): the A form reads ANSI, the W form reads
 * UTF-16 folded to Latin-1, exactly like the name arguments. */
static uint32_t find_resource(d2r_cpu *c, const uint32_t *a, int wide,
                              int ex) {
    d2r_memory      *mem = c->mem;
    uint32_t         hmod = a[0];
    /* Both shapes are (HMODULE, lpType, lpName[, wLang]) — TYPE first;
     * FindResourceEx only appends the LANGID, it never reorders. */
    uint32_t         type_arg = a[1];
    uint32_t         name_arg = a[2];
    uint16_t         lang = ex ? (uint16_t)a[3] : 0;
    const rsrc_module *m = resolve_module(mem, hmod);
    d2r_rsrc         t;
    d2r_rsrc_query   q;
    d2r_rsrc_entry   e;
    char             ansi[RSRC_GUEST_NAME_MAX + 1];
    char             tansi[RSRC_GUEST_NAME_MAX + 1];
    uint16_t         wname[RSRC_GUEST_NAME_MAX];
    const char      *type_name = NULL;   /* string-type path, else NULL */
    uint32_t         rc;

    if (!m) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_DATA_NOT_FOUND);
        return 0;
    }
    if (d2r_rsrc_open(&t, m->bytes, m->len) != D2R_RSRC_OK) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_DATA_NOT_FOUND);
        return 0;
    }

    memset(&q, 0, sizeof q);
    q.have_lang = ex;
    q.lang      = lang;

    if (is_makeint(type_arg)) {
        q.type_id = type_arg;
    } else if (wide) {
        uint32_t wlen = 0;
        if (read_guest_utf16(mem, type_arg, wname, &wlen)) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        if (wlen > RSRC_GUEST_NAME_MAX) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        for (uint32_t i = 0; i < wlen; i++) {
            if (wname[i] > 0xFFu) {
                d2r_SetLastError(D2R_ERROR_RESOURCE_TYPE_NOT_FOUND);
                return 0;
            }
            tansi[i] = (char)wname[i];
        }
        tansi[wlen] = 0;
        type_name   = tansi;
    } else {
        uint32_t tlen = 0;
        if (read_guest_ansi(mem, type_arg, tansi, &tlen)) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        type_name = tansi;
    }
    if (type_name) {
        q.type_ansi = type_name;
        if (d2r_rsrc_names_of_type_named(&t, type_name, NULL, 0) == 0) {
            /* the type directory does not exist: Win32 reports the
             * TYPE, not the name, as missing */
            d2r_SetLastError(D2R_ERROR_RESOURCE_TYPE_NOT_FOUND);
            return 0;
        }
    } else if (d2r_rsrc_names_of_type(&t, type_arg, NULL, 0) == 0) {
        /* the type directory does not exist: Win32 reports the TYPE,
         * not the name, as missing */
        d2r_SetLastError(D2R_ERROR_RESOURCE_TYPE_NOT_FOUND);
        return 0;
    }

    if (is_makeint(name_arg)) {
        q.name_id = name_arg;
    } else if (wide) {
        uint32_t wlen = 0;
        if (read_guest_utf16(mem, name_arg, wname, &wlen)) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        /* fold the UTF-16 name to its Latin-1 ANSI view when it fits */
        if (wlen > RSRC_GUEST_NAME_MAX) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        for (uint32_t i = 0; i < wlen; i++) {
            if (wname[i] > 0xFFu) {
                d2r_SetLastError(D2R_ERROR_RESOURCE_NAME_NOT_FOUND);
                return 0;
            }
            ansi[i] = (char)wname[i];
        }
        ansi[wlen]   = 0;
        q.name_ansi  = ansi;
    } else {
        uint32_t alen = 0;
        if (read_guest_ansi(mem, name_arg, ansi, &alen)) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        q.name_ansi = ansi;
    }

    rc = (uint32_t)d2r_rsrc_find_q(&t, &q, &e);
    if (rc != D2R_RSRC_OK) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_NAME_NOT_FOUND);
        return 0;
    }
    {
        uint32_t h = hrsrc_mint(&e, m->handle,
                                q.type_ansi == NULL, q.type_id, type_name,
                                q.name_ansi == NULL, q.name_id,
                                q.name_ansi,
                                q.name_ansi ? strlen(q.name_ansi) : 0);
        if (!h) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        return h;
    }
}

/* HRSRC FindResourceA(HMODULE, LPCSTR, LPCSTR) */
static uint32_t a_FindResourceA(d2r_cpu *c, const uint32_t *a) {
    return find_resource(c, a, 0, 0);
}

/* HRSRC FindResourceW(HMODULE, LPCWSTR, LPCWSTR) */
static uint32_t a_FindResourceW(d2r_cpu *c, const uint32_t *a) {
    return find_resource(c, a, 1, 0);
}

/* HRSRC FindResourceExA(HMODULE, LPCSTR type, LPCSTR name, WORD lang) */
static uint32_t a_FindResourceExA(d2r_cpu *c, const uint32_t *a) {
    return find_resource(c, a, 0, 1);
}

/* HRSRC FindResourceExW(HMODULE, LPCWSTR type, LPCWSTR name, WORD lang) */
static uint32_t a_FindResourceExW(d2r_cpu *c, const uint32_t *a) {
    return find_resource(c, a, 1, 1);
}

/* HGLOBAL LoadResource(HMODULE, HRSRC) — copies the leaf payload into
 * the guest arena once and caches the copy in the HRSRC slot (Win32
 * LoadResource is idempotent and its result must not be freed twice). */
static uint32_t a_LoadResource(d2r_cpu *c, const uint32_t *a) {
    d2r_memory  *mem = c->mem;
    hrsrc_slot  *s;
    uint32_t     block, heap;
    const uint8_t *data;
    uint32_t     len;

    pthread_mutex_lock(&g_rsrc_mu);
    s = hrsrc_by_handle(a[1]);
    if (!s || (a[0] != 0 && a[0] != s->module)) {
        pthread_mutex_unlock(&g_rsrc_mu);
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (s->hglobal) {
        uint32_t cached = s->hglobal;
        pthread_mutex_unlock(&g_rsrc_mu);
        return cached;
    }
    data = s->data;
    len  = s->len;
    heap = d2r_GetProcessHeap(mem);
    block = heap ? d2r_HeapAlloc(mem, heap, 0, len) : 0;
    if (!block) {
        pthread_mutex_unlock(&g_rsrc_mu);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    {
        uint8_t *dst = d2r_mem_host_ptr(mem, block, len);
        if (!dst) {
            d2r_HeapFree(mem, heap, 0, block);
            pthread_mutex_unlock(&g_rsrc_mu);
            d2r_SetLastError(D2R_ERROR_INVALID_ADDRESS);
            return 0;
        }
        memcpy(dst, data, len);
    }
    s->hglobal = block;
    pthread_mutex_unlock(&g_rsrc_mu);
    return block;
}

/* LPVOID LockResource(HGLOBAL) — Win32 never fails; the handle IS the
 * linear address of the arena copy (LoadResource made it readable). */
static uint32_t a_LockResource(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return a[0];
}

/* DWORD SizeofResource(HMODULE, HRSRC) */
static uint32_t a_SizeofResource(d2r_cpu *c, const uint32_t *a) {
    uint32_t rc = 0;
    int      found = 0;
    (void)c;
    pthread_mutex_lock(&g_rsrc_mu);
    {
        hrsrc_slot *s = hrsrc_by_handle(a[1]);
        if (s && (a[0] == 0 || a[0] == s->module)) {
            rc = s->len;
            found = 1;
        }
    }
    pthread_mutex_unlock(&g_rsrc_mu);
    if (!found) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return rc;
}

/* BOOL FreeResource(HGLOBAL) — releases the LoadResource copy; the
 * HRSRC stays usable (a later LoadResource re-copies, like Win32). */
static uint32_t a_FreeResource(d2r_cpu *c, const uint32_t *a) {
    d2r_memory  *mem = c->mem;
    uint32_t     h = a[0];
    uint32_t     heap;
    int          found = 0;
    if (h == 0) return 1; /* Win32: freeing NULL succeeds (no-op) */
    heap = d2r_GetProcessHeap(mem);
    pthread_mutex_lock(&g_rsrc_mu);
    for (uint32_t i = 0; i < D2R_RSRC_MAX_HRSRC; i++) {
        if (g_hrsrc[i].in_use && g_hrsrc[i].hglobal == h) {
            g_hrsrc[i].hglobal = 0;
            found = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_rsrc_mu);
    if (!found) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (!d2r_HeapFree(mem, heap, 0, h)) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    return 1;
}

/* UTF-16LE -> Latin-1 ANSI fold for EnumResourceNamesA name strings;
 * code units above 0xFF become '?'. Returns the folded length. */
static uint32_t fold_utf16_ansi(const void *utf16, uint16_t cch, char out[]) {
    const uint8_t *u = utf16;
    for (uint16_t i = 0; i < cch; i++) {
        uint32_t unit = (uint32_t)u[2 * i] | ((uint32_t)u[2 * i + 1] << 8);
        out[i] = unit > 0xFFu ? '?' : (char)unit;
    }
    out[cch] = 0;
    return cch;
}

/* BOOL EnumResourceNamesA/W(HMODULE, LPC[T]STR type, cb, lParam). The
 * type argument may be MAKEINTRESOURCE or a guest string (custom
 * types, case-folded like everywhere else; the A form reads ANSI, the
 * W form reads UTF-16 folded to Latin-1). The callback is guest code:
 * BOOL (stdcall)(HMODULE, TCHAR *name, TCHAR *type, LONG_PTR lParam);
 * returning 0 stops the enumeration and the adapter reports success
 * (Win32 quirk: TRUE either way unless the module/type itself is
 * wrong). The TYPE argument reaches the callback as passed — the
 * MAKEINTRESOURCE ID or the guest string pointer. */
static uint32_t enum_resource_names(d2r_cpu *c, const uint32_t *a,
                                    int wide) {
    d2r_memory        *mem = c->mem;
    uint32_t           hmod = a[0], type_arg = a[1], cb = a[2], lparam = a[3];
    const rsrc_module *m = resolve_module(mem, hmod);
    d2r_rsrc           t;
    char               tansi[RSRC_GUEST_NAME_MAX + 1];
    uint16_t           wname[RSRC_GUEST_NAME_MAX];
    const char        *type_name = NULL; /* string-type path, else NULL */
    uint32_t           total, heap;
    uint32_t           name_va = 0;

    if (!m) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_DATA_NOT_FOUND);
        return 0;
    }
    if (d2r_rsrc_open(&t, m->bytes, m->len) != D2R_RSRC_OK) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_DATA_NOT_FOUND);
        return 0;
    }
    if (is_makeint(type_arg)) {
        total = d2r_rsrc_names_of_type(&t, type_arg, NULL, 0);
    } else {
        if (wide) {
            uint32_t wlen = 0;
            if (read_guest_utf16(mem, type_arg, wname, &wlen)) {
                d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                return 0;
            }
            if (wlen > RSRC_GUEST_NAME_MAX) {
                d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                return 0;
            }
            for (uint32_t i = 0; i < wlen; i++) {
                if (wname[i] > 0xFFu) {
                    d2r_SetLastError(D2R_ERROR_RESOURCE_TYPE_NOT_FOUND);
                    return 0;
                }
                tansi[i] = (char)wname[i];
            }
            tansi[wlen] = 0;
        } else {
            uint32_t tlen = 0;
            if (read_guest_ansi(mem, type_arg, tansi, &tlen)) {
                d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                return 0;
            }
        }
        type_name = tansi;
        total = d2r_rsrc_names_of_type_named(&t, tansi, NULL, 0);
    }
    if (total == 0) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_TYPE_NOT_FOUND);
        return 0;
    }

    heap = d2r_GetProcessHeap(mem);
    if (!heap) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    name_va = d2r_HeapAlloc(mem, heap, 0, 2u * (RSRC_GUEST_NAME_MAX + 1u));
    if (!name_va) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    {
        uint8_t *buf = d2r_mem_host_ptr(mem, name_va,
                                        2u * (RSRC_GUEST_NAME_MAX + 1u));
        if (!buf) {
            d2r_HeapFree(mem, heap, 0, name_va);
            d2r_SetLastError(D2R_ERROR_INVALID_ADDRESS);
            return 0;
        }

        for (uint32_t i = 0; i < total; i++) {
            d2r_rsrc_name nm;
            uint32_t      name_arg;
            uint32_t      args[4];
            uint32_t      eax;
            int           rc;
            rc = type_name
                     ? d2r_rsrc_name_at_named(&t, type_name, i, &nm)
                     : d2r_rsrc_name_at(&t, type_arg, i, &nm);
            if (rc != D2R_RSRC_OK)
                break;
            if (nm.id) {
                name_arg = nm.id; /* MAKEINTRESOURCE */
            } else if (!wide) {
                char ansi[RSRC_GUEST_NAME_MAX + 1];
                if (nm.cch > RSRC_GUEST_NAME_MAX) break;
                fold_utf16_ansi(nm.utf16, nm.cch, ansi);
                memcpy(buf, ansi, (size_t)nm.cch + 1u);
                name_arg = name_va;
            } else {
                if (nm.cch > RSRC_GUEST_NAME_MAX) break;
                memcpy(buf, nm.utf16, (size_t)2u * nm.cch);
                buf[2u * nm.cch] = 0;
                buf[2u * nm.cch + 1u] = 0;
                name_arg = name_va;
            }
            args[0] = hmod;
            args[1] = name_arg;
            args[2] = type_arg;
            args[3] = lparam;
            eax = d2r_call_guest(c, cb, args, 4);
            if (eax == 0) break; /* guest stopped the enumeration */
        }
    }
    d2r_HeapFree(mem, heap, 0, name_va);
    return 1;
}

static uint32_t a_EnumResourceNamesA(d2r_cpu *c, const uint32_t *a) {
    return enum_resource_names(c, a, 0);
}

static uint32_t a_EnumResourceNamesW(d2r_cpu *c, const uint32_t *a) {
    return enum_resource_names(c, a, 1);
}

/* BOOL EnumResourceTypesA/W(HMODULE, ENUMRESTYPEPROC cb, LPARAM lParam).
 * The callback is guest code:
 * BOOL (stdcall)(HMODULE, TCHAR *type, LONG_PTR lParam); returning 0
 * stops the enumeration and the adapter still reports success (Win32
 * reports failure only for the module/directory itself). The TYPE
 * argument reaches the callback as a MAKEINTRESOURCE ID or a guest
 * string pointer (the A form carries a Latin-1 fold, the W form the
 * UTF-16 view copied into the guest). A module whose .rsrc cannot be
 * opened fails with ERROR_RESOURCE_DATA_NOT_FOUND; a module with an
 * (empty) resource directory succeeds with zero callback calls. */
static uint32_t enum_resource_types(d2r_cpu *c, const uint32_t *a,
                                    int wide) {
    d2r_memory        *mem = c->mem;
    uint32_t           hmod = a[0], cb = a[1], lparam = a[2];
    const rsrc_module *m = resolve_module(mem, hmod);
    d2r_rsrc           t;
    uint32_t           total, heap, type_va = 0;

    if (!m) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_DATA_NOT_FOUND);
        return 0;
    }
    if (d2r_rsrc_open(&t, m->bytes, m->len) != D2R_RSRC_OK) {
        d2r_SetLastError(D2R_ERROR_RESOURCE_DATA_NOT_FOUND);
        return 0;
    }
    total = d2r_rsrc_types(&t, NULL, 0);

    if (total) {
        heap = d2r_GetProcessHeap(mem);
        if (!heap) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        type_va = d2r_HeapAlloc(mem, heap, 0,
                                2u * (RSRC_GUEST_NAME_MAX + 1u));
        if (!type_va) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
    }
    for (uint32_t i = 0; i < total; i++) {
        d2r_rsrc_type ty;
        uint32_t      type_arg;
        uint32_t      args[3];
        uint32_t      eax;
        if (d2r_rsrc_type_at(&t, i, &ty) != D2R_RSRC_OK)
            break;
        if (ty.id) {
            type_arg = ty.id; /* MAKEINTRESOURCE */
        } else if (ty.cch > RSRC_GUEST_NAME_MAX) {
            break;
        } else {
            uint8_t *buf = d2r_mem_host_ptr(
                mem, type_va, 2u * (RSRC_GUEST_NAME_MAX + 1u));
            if (!buf) break;
            if (wide) {
                memcpy(buf, ty.utf16, (size_t)2u * ty.cch);
                buf[2u * ty.cch]     = 0;
                buf[2u * ty.cch + 1] = 0;
            } else {
                char ansi[RSRC_GUEST_NAME_MAX + 1];
                fold_utf16_ansi(ty.utf16, ty.cch, ansi);
                memcpy(buf, ansi, (size_t)ty.cch + 1u);
            }
            type_arg = type_va;
        }
        args[0] = hmod;
        args[1] = type_arg;
        args[2] = lparam;
        eax = d2r_call_guest(c, cb, args, 3);
        if (eax == 0) break; /* guest stopped the enumeration */
    }
    if (type_va) d2r_HeapFree(mem, d2r_GetProcessHeap(mem), 0, type_va);
    return 1;
}

static uint32_t a_EnumResourceTypesA(d2r_cpu *c, const uint32_t *a) {
    return enum_resource_types(c, a, 0);
}

static uint32_t a_EnumResourceTypesW(d2r_cpu *c, const uint32_t *a) {
    return enum_resource_types(c, a, 1);
}

/* ---- Local adapters: pure marshaling onto the family ---------------- */

static uint32_t a_LocalAlloc(d2r_cpu *c, const uint32_t *a) {
    return d2r_LocalAlloc(c->mem, a[0], a[1]);
}
static uint32_t a_LocalFree(d2r_cpu *c, const uint32_t *a) {
    return d2r_LocalFree(c->mem, a[0]);
}
static uint32_t a_LocalReAlloc(d2r_cpu *c, const uint32_t *a) {
    return d2r_LocalReAlloc(c->mem, a[0], a[1], a[2]);
}
static uint32_t a_LocalSize(d2r_cpu *c, const uint32_t *a) {
    return d2r_LocalSize(c->mem, a[0]);
}
static uint32_t a_LocalLock(d2r_cpu *c, const uint32_t *a) {
    return d2r_LocalLock(c->mem, a[0]);
}
static uint32_t a_LocalUnlock(d2r_cpu *c, const uint32_t *a) {
    return d2r_LocalUnlock(c->mem, a[0]);
}
static uint32_t a_LocalDiscard(d2r_cpu *c, const uint32_t *a) {
    return d2r_LocalDiscard(c->mem, a[0]);
}

/* ---- registration / introspection ------------------------------------ */

static const d2r_rsrc_adapter g_table[] = {
    /* catalogue-verified rows (metadata/win32-import-contracts.json) */
    {K32, "FindResourceA",     a_FindResourceA,     3, D2R_CONV_STDCALL},
    {K32, "LoadResource",      a_LoadResource,      2, D2R_CONV_STDCALL},
    {K32, "LockResource",      a_LockResource,      1, D2R_CONV_STDCALL},
    {K32, "SizeofResource",    a_SizeofResource,    2, D2R_CONV_STDCALL},
    {K32, "FreeResource",      a_FreeResource,      1, D2R_CONV_STDCALL},
    /* beyond-census rows: no contract rows yet — the contract-gated
     * dispatcher traps their thunks until the catalogue adds them.
     * FindResourceEx* takes (hmod, TYPE, name, LANGID) — TYPE first.  */
    {K32, "FindResourceW",     a_FindResourceW,     3, D2R_CONV_STDCALL},
    {K32, "FindResourceExA",   a_FindResourceExA,   4, D2R_CONV_STDCALL},
    {K32, "FindResourceExW",   a_FindResourceExW,   4, D2R_CONV_STDCALL},
    {K32, "EnumResourceNamesA", a_EnumResourceNamesA, 4, D2R_CONV_STDCALL},
    {K32, "EnumResourceNamesW", a_EnumResourceNamesW, 4, D2R_CONV_STDCALL},
    {K32, "EnumResourceTypesA", a_EnumResourceTypesA, 3, D2R_CONV_STDCALL},
    {K32, "EnumResourceTypesW", a_EnumResourceTypesW, 3, D2R_CONV_STDCALL},
    {K32, "LocalAlloc",        a_LocalAlloc,        2, D2R_CONV_STDCALL},
    {K32, "LocalFree",         a_LocalFree,         1, D2R_CONV_STDCALL},
    {K32, "LocalReAlloc",      a_LocalReAlloc,      3, D2R_CONV_STDCALL},
    {K32, "LocalSize",         a_LocalSize,         1, D2R_CONV_STDCALL},
    {K32, "LocalLock",         a_LocalLock,         1, D2R_CONV_STDCALL},
    {K32, "LocalUnlock",       a_LocalUnlock,       1, D2R_CONV_STDCALL},
    {K32, "LocalDiscard",      a_LocalDiscard,      1, D2R_CONV_STDCALL},
};

const d2r_rsrc_adapter *d2r_kernel32_rsrc_table(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof g_table / sizeof g_table[0]);
    return g_table;
}

int d2r_register_kernel32_rsrc(void) {
    for (size_t i = 0; i < sizeof g_table / sizeof g_table[0]; i++) {
        const d2r_rsrc_adapter *e = &g_table[i];
        if (d2r_register_shim_ex(e->dll, e->name, e->fn, e->nargs, e->conv,
                                 "kernel32_rsrc",
                                 "resource + Local* family over PE .rsrc "
                                 "trees and the heap shim; the census-MISSING "
                                 "rows k_gaps named are owned here",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    }
    return 0;
}

void d2r_rsrc_reset(void) {
    pthread_mutex_lock(&g_rsrc_mu);
    memset(g_modules, 0, sizeof g_modules);
    memset(g_hrsrc, 0, sizeof g_hrsrc);
    pthread_mutex_unlock(&g_rsrc_mu);
    pthread_mutex_lock(&g_local_mu);
    memset(g_local, 0, sizeof g_local);
    pthread_mutex_unlock(&g_local_mu);
}
