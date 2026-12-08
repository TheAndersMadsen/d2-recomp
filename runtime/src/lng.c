/* d2r/lng.c — PE32 resource (language DLL) minimal reader.
 *
 * Implements d2r/lng.h: raw-file PE32 header parse, data directory [2],
 * and the three-level resource tree walk (type -> name -> language ->
 * data entry) with leaf payload views, plus RT_MESSAGETABLE and
 * RT_STRING decoders and a UTF-16LE -> UTF-8 transcoder.
 *
 * Layout facts encoded here (verified against priv/game/1.14d/D2.LNG,
 * see docs/fleet/LNG_READER.md): directory entry offsets — subdirectory
 * OR data-entry pointers — are relative to the START of the resource
 * directory, not to the containing directory or the image. All tree
 * structures must lie inside the declared resource-directory extent;
 * leaf payload DataRVA may point anywhere mappable in the raw layout.
 *
 * Hardening (dcc/d2s/tbl policy): every field read is bounds-checked;
 * d2r_lng_open walks and proves the whole tree (depth exactly 3, all
 * directories and data entries inside the .rsrc extent, every leaf's
 * full payload in-range) before the handle is handed out; hostile
 * fan-outs are capped. No allocation, no globals (see lng.h).
 */
#include "d2r/lng.h"

#include <string.h>

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */

const char *d2r_lng_errstr(int err) {
    switch (err) {
    case D2R_LNG_OK:           return "ok";
    case D2R_LNG_ERR_ARG:      return "bad argument";
    case D2R_LNG_ERR_TRUNCATED: return "truncated image";
    case D2R_LNG_ERR_BAD_IMAGE: return "not a PE32 image";
    case D2R_LNG_ERR_NO_RESOURCE: return "no resource directory";
    case D2R_LNG_ERR_BAD_OFFSET: return "resource offset out of range";
    case D2R_LNG_ERR_BAD_TREE: return "malformed resource tree";
    case D2R_LNG_ERR_NOT_FOUND: return "resource not found";
    default:                   return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Bounds-checked little-endian field readers
 * ------------------------------------------------------------------ */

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

/* Raw-layout RVA -> file offset, mirroring pe_image.c: a span must fit
 * inside one region (headers or one section's raw data) — raw adjacency
 * in the file does not imply adjacency in the loaded image. */
static int span_of(const d2r_lng *t, uint32_t rva, uint32_t n, size_t *off) {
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
static int rsrc_span(const d2r_lng *t, uint32_t rva, uint32_t n) {
    return n <= t->rsrc_size && rva >= t->rsrc_rva &&
           rva - t->rsrc_rva <= t->rsrc_size - n;
}

/* ------------------------------------------------------------------ *
 * PE32 header parse (open-time)
 * ------------------------------------------------------------------ */

#define LNG_I386    0x014Cu
#define LNG_PE32    0x010Bu
#define LNG_DIR_RSRC 2u

static int parse_pe(d2r_lng *t) {
    const uint8_t *d = t->data;
    size_t         len = t->len;
    uint32_t       e_lfanew, coff, opt, nrva, dir_rva, dir_size, sect;
    uint16_t       machine, nsections, sizeopt, magic;

    if (len < 0x40) return D2R_LNG_ERR_TRUNCATED;
    if (d[0] != 'M' || d[1] != 'Z') return D2R_LNG_ERR_BAD_IMAGE;
    if (rd32(d, len, 0x3C, &e_lfanew)) return D2R_LNG_ERR_TRUNCATED;
    coff = e_lfanew + 4;
    if (e_lfanew > len || coff > len || len - coff < 20)
        return D2R_LNG_ERR_TRUNCATED;
    if (d[e_lfanew] != 'P' || d[e_lfanew + 1] != 'E' ||
        d[e_lfanew + 2] != 0 || d[e_lfanew + 3] != 0)
        return D2R_LNG_ERR_BAD_IMAGE;

    if (rd16(d, len, coff + 0, &machine) ||
        rd16(d, len, coff + 2, &nsections) ||
        rd16(d, len, coff + 16, &sizeopt))
        return D2R_LNG_ERR_TRUNCATED;
    if (machine != LNG_I386) return D2R_LNG_ERR_BAD_IMAGE;
    if (nsections > D2R_LNG_MAX_SECTIONS) return D2R_LNG_ERR_BAD_IMAGE;
    if (sizeopt < 96) return D2R_LNG_ERR_BAD_IMAGE;
    opt = coff + 20;
    if ((uint64_t)opt + sizeopt > len) return D2R_LNG_ERR_TRUNCATED;

    if (rd16(d, len, opt + 0, &magic)) return D2R_LNG_ERR_TRUNCATED;
    if (magic != LNG_PE32) return D2R_LNG_ERR_BAD_IMAGE;
    if (rd32(d, len, opt + 60, &t->size_of_headers))
        return D2R_LNG_ERR_TRUNCATED;
    if (t->size_of_headers == 0 || (size_t)t->size_of_headers > len)
        return D2R_LNG_ERR_BAD_IMAGE;
    if (rd32(d, len, opt + 92, &nrva)) return D2R_LNG_ERR_TRUNCATED;
    if (nrva <= LNG_DIR_RSRC) return D2R_LNG_ERR_NO_RESOURCE;
    if (96u + 8u * nrva > sizeopt) return D2R_LNG_ERR_BAD_IMAGE;

    if (rd32(d, len, opt + 96 + 8 * LNG_DIR_RSRC + 0, &dir_rva) ||
        rd32(d, len, opt + 96 + 8 * LNG_DIR_RSRC + 4, &dir_size))
        return D2R_LNG_ERR_TRUNCATED;
    if (dir_rva == 0) return D2R_LNG_ERR_NO_RESOURCE;
    if (dir_size == 0) return D2R_LNG_ERR_BAD_IMAGE;

    sect = opt + sizeopt;
    if ((uint64_t)sect + 40ull * nsections > len)
        return D2R_LNG_ERR_TRUNCATED;
    t->nsections = nsections;
    for (uint32_t i = 0; i < nsections; i++) {
        uint32_t o = sect + 40 * i;
        if (rd32(d, len, o + 12, &t->sections[i].rva) ||
            rd32(d, len, o + 16, &t->sections[i].rawsize) ||
            rd32(d, len, o + 20, &t->sections[i].rawptr))
            return D2R_LNG_ERR_TRUNCATED;
        /* A raw tail cut by the buffer end is tolerated here (tbl's
         * buffer-wins policy): only tree-referenced extents are proven,
         * and every later access is span-checked against BOTH the
         * declared section extent and len. */
    }

    /* the directory extent must be mappable in the raw layout */
    {
        size_t off;
        if (!span_of(t, dir_rva, dir_size, &off))
            return D2R_LNG_ERR_BAD_IMAGE;
    }
    t->rsrc_rva  = dir_rva;
    t->rsrc_size = dir_size;
    return D2R_LNG_OK;
}

/* ------------------------------------------------------------------ *
 * Resource tree walk
 * ------------------------------------------------------------------ */

#define LNG_DIR_BYTES    16u   /* IMAGE_RESOURCE_DIRECTORY header        */
#define LNG_ENTRY_BYTES  8u    /* IMAGE_RESOURCE_DIRECTORY_ENTRY         */
#define LNG_DATA_BYTES   16u   /* IMAGE_RESOURCE_DATA_ENTRY              */
#define LNG_MAX_DIRS     4096u /* hostile fan-out budget                 */
/* Directory levels: root (its entries = types), type dirs (entries =
 * names) and name dirs (entries = LANGUAGES pointing at data entries) —
 * verified against the real D2.LNG: root@0 -> type@1 -> name@2 -> DATA.
 * Leaves therefore hang off depth-2 directories. */
#define LNG_TREE_DEPTH   2
#define LNG_NAME_HI      0x80000000u
#define LNG_OFF_HI       0x80000000u

typedef enum {
    LNG_WALK_COUNT, /* validate the whole tree, count leaves (open)      */
    LNG_WALK_AT,    /* stop at the want_index'th leaf                    */
    LNG_WALK_FIND,  /* stop at the leaf matching the three IDs           */
} lng_walk_mode;

typedef struct {
    lng_walk_mode  mode;
    uint32_t       want_index;
    uint16_t       want_type;
    uint32_t       want_name;
    uint16_t       want_lang;
    uint32_t       dirs_seen;
    uint32_t       leaf_index;
    d2r_lng_entry *out;
    int            done;
} lng_walk;

typedef struct {
    uint32_t      id;
    int           is_id;
    const void   *utf16; /* named levels: borrowed UTF-16LE view          */
    uint16_t      cch;
} lng_lvl;

static int walk_dir(const d2r_lng *t, lng_walk *w, uint32_t dir_rva,
                    int depth, const lng_lvl *type, const lng_lvl *name,
                    const lng_lvl *lang);

/* Fill a leaf result. Returns 1 when the caller's query is satisfied. */
static int leaf_record(const d2r_lng *t, lng_walk *w, const lng_lvl *type,
                       const lng_lvl *name, const lng_lvl *lang,
                       uint32_t data_rva, uint32_t data_len,
                       uint32_t codepage) {
    d2r_lng_entry e;
    memset(&e, 0, sizeof e);
    e.type     = (type && type->is_id) ? (uint16_t)type->id : 0;
    if (name && name->is_id) {
        e.name = name->id;
    } else if (name) {
        e.name_utf16 = name->utf16;
        e.name_cch   = name->cch;
    }
    e.lang     = (lang && lang->is_id) ? (uint16_t)lang->id : 0;
    {
        size_t off = 0;
        if (!span_of(t, data_rva, data_len, &off)) return -1;
        e.data     = t->data + off;
        e.data_len = data_len;
    }
    e.codepage = codepage;

    switch (w->mode) {
    case LNG_WALK_COUNT:
        w->leaf_index++;
        return 0;
    case LNG_WALK_AT:
        if (w->leaf_index++ == w->want_index) {
            if (w->out) *w->out = e;
            return 1;
        }
        return 0;
    case LNG_WALK_FIND:
    default:
        w->leaf_index++;
        if (type && type->is_id && (uint16_t)type->id == w->want_type &&
            name && name->is_id && name->id == w->want_name &&
            lang && lang->is_id && (uint16_t)lang->id == w->want_lang) {
            if (w->out) *w->out = e;
            return 1;
        }
        return 0;
    }
}

/* Visit one directory entry: descend into a subdirectory or record a
 * leaf. Returns 0 = continue, 1 = query satisfied, <0 = error code. */
/* Visit one directory entry: descend into a subdirectory or record a
 * leaf. Returns 0 = continue, 1 = query satisfied, <0 = error code.
 * `e_name` is this entry's own id-or-name (this level's descriptor),
 * `e_off` the subdirectory/data-entry pointer — both relative to the
 * .rsrc base where offsetted. */
static int visit_entry(const d2r_lng *t, lng_walk *w, uint32_t e_name,
                       uint32_t e_off, int depth, const lng_lvl *type,
                       const lng_lvl *name, const lng_lvl *lang) {
    lng_lvl self;
    memset(&self, 0, sizeof self);
    if (e_name & LNG_NAME_HI) {
        /* inline UTF-16 name: u16 cch, then cch code units; the string
         * offset is relative to the .rsrc base, like every other */
        uint32_t str_rva = t->rsrc_rva + (e_name & ~LNG_NAME_HI);
        uint16_t cch;
        size_t   off;
        if (!rsrc_span(t, str_rva, 2)) return D2R_LNG_ERR_BAD_OFFSET;
        if (!span_of(t, str_rva, 2, &off)) return D2R_LNG_ERR_BAD_OFFSET;
        if (rd16(t->data, t->len, off, &cch)) return D2R_LNG_ERR_BAD_OFFSET;
        if (!rsrc_span(t, str_rva, 2u + 2u * cch))
            return D2R_LNG_ERR_BAD_OFFSET;
        if (!span_of(t, str_rva, 2u + 2u * cch, &off))
            return D2R_LNG_ERR_BAD_OFFSET;
        self.utf16 = t->data + off + 2;
        self.cch   = cch;
        self.is_id = 0;
    } else {
        self.id    = e_name;
        self.is_id = 1;
    }

    if (e_off & LNG_OFF_HI) {
        /* subdirectory; offsets are relative to the .rsrc start */
        uint32_t child = t->rsrc_rva + (e_off & ~LNG_OFF_HI);
        if (depth >= LNG_TREE_DEPTH) return D2R_LNG_ERR_BAD_TREE;
        if (!rsrc_span(t, child, LNG_DIR_BYTES))
            return D2R_LNG_ERR_BAD_OFFSET;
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
        if (depth != LNG_TREE_DEPTH) return D2R_LNG_ERR_BAD_TREE;
        if (!rsrc_span(t, de, LNG_DATA_BYTES))
            return D2R_LNG_ERR_BAD_OFFSET;
        if (!span_of(t, de, LNG_DATA_BYTES, &off))
            return D2R_LNG_ERR_BAD_OFFSET;
        if (rd32(t->data, t->len, off + 0, &drva) ||
            rd32(t->data, t->len, off + 4, &dsize) ||
            rd32(t->data, t->len, off + 8, &cp))
            return D2R_LNG_ERR_BAD_OFFSET;
        hit = leaf_record(t, w, type, name, &self, drva, dsize, cp);
        if (hit < 0) return D2R_LNG_ERR_BAD_OFFSET;
        return hit;
    }
}

static int walk_dir(const d2r_lng *t, lng_walk *w, uint32_t dir_rva,
                    int depth, const lng_lvl *type, const lng_lvl *name,
                    const lng_lvl *lang) {
    uint16_t nname, nid;
    size_t   off;
    uint32_t n, span;

    if (++w->dirs_seen > LNG_MAX_DIRS) return D2R_LNG_ERR_BAD_TREE;
    if (!rsrc_span(t, dir_rva, LNG_DIR_BYTES))
        return D2R_LNG_ERR_BAD_OFFSET;
    if (!span_of(t, dir_rva, LNG_DIR_BYTES, &off))
        return D2R_LNG_ERR_BAD_OFFSET;
    if (rd16(t->data, t->len, off + 12, &nname) ||
        rd16(t->data, t->len, off + 14, &nid))
        return D2R_LNG_ERR_BAD_OFFSET;

    n = (uint32_t)nname + nid;
    span = LNG_DIR_BYTES + LNG_ENTRY_BYTES * n;
    if (!rsrc_span(t, dir_rva, span)) return D2R_LNG_ERR_BAD_OFFSET;
    if (!span_of(t, dir_rva, span, &off)) return D2R_LNG_ERR_BAD_OFFSET;

    for (uint32_t i = 0; i < n; i++) {
        uint32_t e_name, e_off;
        int      rc;
        size_t   eo = off + LNG_DIR_BYTES + LNG_ENTRY_BYTES * i;
        if (rd32(t->data, t->len, eo + 0, &e_name) ||
            rd32(t->data, t->len, eo + 4, &e_off))
            return D2R_LNG_ERR_BAD_OFFSET;
        rc = visit_entry(t, w, e_name, e_off, depth, type, name, lang);
        if (rc) return rc;
    }
    return 0;
}

static int walk_all(const d2r_lng *t, lng_walk *w) {
    lng_lvl none;
    memset(&none, 0, sizeof none);
    return walk_dir(t, w, t->rsrc_rva, 0, &none, &none, &none);
}

/* ------------------------------------------------------------------ *
 * Public API
 * ------------------------------------------------------------------ */

int d2r_lng_open(d2r_lng *t, const void *bytes, size_t len) {
    lng_walk w;
    int      rc;

    if (t) memset(t, 0, sizeof *t);
    if (!t || !bytes || len == 0) return D2R_LNG_ERR_ARG;
    t->data = bytes;
    t->len  = len;

    rc = parse_pe(t);
    if (rc != D2R_LNG_OK) {
        memset(t, 0, sizeof *t);
        return rc;
    }

    memset(&w, 0, sizeof w);
    w.mode = LNG_WALK_COUNT;
    rc = walk_all(t, &w);
    if (rc != D2R_LNG_OK) {
        memset(t, 0, sizeof *t);
        return rc;
    }
    t->leaf_count = w.leaf_index;
    return D2R_LNG_OK;
}

uint32_t d2r_lng_count(const d2r_lng *t) {
    return t ? t->leaf_count : 0;
}

static int query_common(const d2r_lng *t, lng_walk *w, d2r_lng_entry *out) {
    int rc;
    if (!t || !t->data) return D2R_LNG_ERR_ARG;
    rc = walk_all(t, w);
    if (rc > 0) return D2R_LNG_OK; /* query satisfied */
    if (rc < 0) return rc;         /* error code */
    (void)out;
    return D2R_LNG_ERR_NOT_FOUND;
}

int d2r_lng_at(const d2r_lng *t, uint32_t index, d2r_lng_entry *out) {
    lng_walk w;
    if (t && index >= t->leaf_count) return D2R_LNG_ERR_NOT_FOUND;
    memset(&w, 0, sizeof w);
    w.mode       = LNG_WALK_AT;
    w.want_index = index;
    w.out        = out;
    return query_common(t, &w, out);
}

int d2r_lng_find(const d2r_lng *t, uint16_t type, uint32_t name,
                 uint16_t lang, d2r_lng_entry *out) {
    lng_walk w;
    if (!t) return D2R_LNG_ERR_ARG;
    memset(&w, 0, sizeof w);
    w.mode      = LNG_WALK_FIND;
    w.want_type = type;
    w.want_name = name;
    w.want_lang = lang;
    w.out       = out;
    return query_common(t, &w, out);
}

/* Provenance: the entry must view bytes that belong to this handle. */
static int entry_owned(const d2r_lng *t, const d2r_lng_entry *e) {
    return t && t->data && e && e->data &&
           (size_t)(e->data - t->data) <= t->len &&
           e->data_len <= t->len - (size_t)(e->data - t->data);
}

int d2r_lng_msg(const d2r_lng *t, const d2r_lng_entry *mt, uint32_t id,
                const void **text, uint32_t *len, uint32_t *flags) {
    const uint8_t *d;
    uint32_t       nblocks, pos, walked = 0;

    if (!entry_owned(t, mt)) return D2R_LNG_ERR_ARG;
    d = mt->data;
    if (mt->data_len < 4) return D2R_LNG_ERR_BAD_OFFSET;
    nblocks = (uint32_t)d[0] | ((uint32_t)d[1] << 8) |
              ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
    if (nblocks > D2R_LNG_MAX_MSG_BLOCKS) return D2R_LNG_ERR_BAD_TREE;

    pos = 4;
    for (uint32_t b = 0; b < nblocks; b++) {
        uint32_t low, high, eoff, epos;
        if (pos > mt->data_len || mt->data_len - pos < 12)
            return D2R_LNG_ERR_BAD_OFFSET;
        low  = (uint32_t)d[pos] | ((uint32_t)d[pos + 1] << 8) |
               ((uint32_t)d[pos + 2] << 16) | ((uint32_t)d[pos + 3] << 24);
        high = (uint32_t)d[pos + 4] | ((uint32_t)d[pos + 5] << 8) |
               ((uint32_t)d[pos + 6] << 16) | ((uint32_t)d[pos + 7] << 24);
        eoff = (uint32_t)d[pos + 8] | ((uint32_t)d[pos + 9] << 8) |
               ((uint32_t)d[pos + 10] << 16) | ((uint32_t)d[pos + 11] << 24);
        pos += 12;
        if (high < low) return D2R_LNG_ERR_BAD_TREE;
        if (eoff > mt->data_len) return D2R_LNG_ERR_BAD_OFFSET;
        epos = eoff; /* entries are addressed per block (data-relative) */

        for (uint32_t mid = low; ; mid++) {
            uint32_t elen, eflags, stride;
            const uint8_t *body;
            if (epos > mt->data_len || mt->data_len - epos < 4)
                return D2R_LNG_ERR_BAD_OFFSET;
            elen   = (uint32_t)d[epos] | ((uint32_t)d[epos + 1] << 8);
            eflags = (uint32_t)d[epos + 2] | ((uint32_t)d[epos + 3] << 8);
            if (elen < 4 || elen > mt->data_len - epos)
                return D2R_LNG_ERR_BAD_OFFSET;
            stride = (elen + 3u) & ~3u;
            if (stride == 0) return D2R_LNG_ERR_BAD_TREE;
            body = d + epos + 4;
            if (++walked > (1u << 20)) return D2R_LNG_ERR_BAD_TREE;

            if (mid == id) {
                uint32_t blen = elen - 4;
                if (eflags == 0) {
                    /* ANSI: trim at the first NUL, like the Win32 reader */
                    const void *nul = memchr(body, 0, blen);
                    if (nul) blen = (uint32_t)((const uint8_t *)nul - body);
                } else {
                    /* UTF-16LE: whole code units, trailing NULs trimmed */
                    blen &= ~1u;
                    while (blen >= 2 &&
                           body[blen - 1] == 0 && body[blen - 2] == 0)
                        blen -= 2;
                }
                if (text)  *text  = body;
                if (len)   *len   = blen;
                if (flags) *flags = eflags;
                return D2R_LNG_OK;
            }
            epos += stride;
            if (mid == high) break;
        }
    }
    return D2R_LNG_ERR_NOT_FOUND;
}

int d2r_lng_string(const d2r_lng *t, const d2r_lng_entry *st,
                   uint32_t index, const void **utf16, uint16_t *cch) {
    const uint8_t *d;
    uint32_t       pos = 0;

    if (!entry_owned(t, st)) return D2R_LNG_ERR_ARG;
    if (index >= D2R_LNG_STRING_SLOTS) return D2R_LNG_ERR_ARG;
    d = st->data;
    for (uint32_t slot = 0; slot < D2R_LNG_STRING_SLOTS; slot++) {
        uint16_t n;
        if (pos > st->data_len || st->data_len - pos < 2)
            return D2R_LNG_ERR_BAD_OFFSET;
        n = (uint16_t)(d[pos] | ((uint16_t)d[pos + 1] << 8));
        pos += 2;
        if ((uint32_t)2 * n > st->data_len - pos)
            return D2R_LNG_ERR_BAD_OFFSET;
        if (slot == index) {
            if (n == 0) return D2R_LNG_ERR_NOT_FOUND; /* empty slot */
            if (utf16) *utf16 = d + pos;
            if (cch)   *cch   = n;
            return D2R_LNG_OK;
        }
        pos += 2u * n;
    }
    return D2R_LNG_ERR_NOT_FOUND;
}

int d2r_lng_utf8(const void *utf16, size_t cch, char *out, size_t cap) {
    const uint8_t *s = utf16;
    size_t         si = 0, oi = 0;
    int            truncated = 0;

    if (cch && !s) return D2R_LNG_ERR_ARG;
    if (!out || cap == 0) return D2R_LNG_ERR_ARG;

    while (si < cch) {
        uint32_t u = (uint32_t)s[2 * si] | ((uint32_t)s[2 * si + 1] << 8);
        uint32_t need;
        si++;
        if (u >= 0xD800u && u <= 0xDBFFu) { /* high surrogate */
            uint32_t lo;
            if (si >= cch) return D2R_LNG_ERR_ARG;
            lo = (uint32_t)s[2 * si] | ((uint32_t)s[2 * si + 1] << 8);
            if (lo < 0xDC00u || lo > 0xDFFFu) return D2R_LNG_ERR_ARG;
            si++;
            u = 0x10000u + ((u - 0xD800u) << 10) + (lo - 0xDC00u);
        } else if (u >= 0xDC00u && u <= 0xDFFFu) {
            return D2R_LNG_ERR_ARG; /* lone low surrogate */
        }

        need = u < 0x80u ? 1 : u < 0x800u ? 2 : u < 0x10000u ? 3 : 4;
        if (oi + need > cap - 1) {
            truncated = 1;
            continue; /* keep validating the rest of the input */
        }
        switch (need) {
        case 1:
            out[oi++] = (char)u;
            break;
        case 2:
            out[oi++] = (char)(0xC0u | (u >> 6));
            out[oi++] = (char)(0x80u | (u & 0x3Fu));
            break;
        case 3:
            out[oi++] = (char)(0xE0u | (u >> 12));
            out[oi++] = (char)(0x80u | ((u >> 6) & 0x3Fu));
            out[oi++] = (char)(0x80u | (u & 0x3Fu));
            break;
        default:
            out[oi++] = (char)(0xF0u | (u >> 18));
            out[oi++] = (char)(0x80u | ((u >> 12) & 0x3Fu));
            out[oi++] = (char)(0x80u | ((u >> 6) & 0x3Fu));
            out[oi++] = (char)(0x80u | (u & 0x3Fu));
            break;
        }
    }
    out[oi] = '\0';
    return truncated ? D2R_LNG_ERR_TRUNCATED : D2R_LNG_OK;
}
