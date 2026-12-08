/* d2r/d2s.c — Diablo II .d2s (v96) save parser/writer. See d2s.h and
 * docs/reversing/D2S.md.
 *
 * Every read is bounds-checked: a bit stream read past the buffer, a section
 * tag mismatch or a stat id missing from the schema is a hard error, never
 * out-of-bounds memory access. The writer is the exact inverse of the parser
 * (unknown bits and alignment padding are kept), so re-serializing a parsed
 * document is byte-identical; the tests pin this.
 */
#include "d2r/d2s.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */
const char *d2r_d2s_errstr(int err)
{
    switch (err) {
    case D2R_D2S_OK:            return "ok";
    case D2R_D2S_ERR_ARG:       return "bad argument";
    case D2R_D2S_ERR_TRUNCATED: return "truncated file";
    case D2R_D2S_ERR_MAGIC:     return "bad magic/section tag";
    case D2R_D2S_ERR_VERSION:   return "unsupported version";
    case D2R_D2S_ERR_SIZE:      return "size field mismatch";
    case D2R_D2S_ERR_CHECKSUM:  return "checksum mismatch";
    case D2R_D2S_ERR_BIT_EOF:   return "bit stream exhausted";
    case D2R_D2S_ERR_ITEM:      return "malformed item";
    case D2R_D2S_ERR_BAD_VALUE: return "field value out of range";
    case D2R_D2S_ERR_LIMIT:     return "structure limit exceeded";
    case D2R_D2S_ERR_SCHEMA:    return "stat id not in ItemStatCost schema";
    case D2R_D2S_ERR_UNKNOWN_ITEM: return "unknown item code";
    case D2R_D2S_ERR_NOMEM:     return "out of memory";
    default:                    return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Checksum: sum = rotl32(sum, 1) + byte, bytes 0x0C..0x0F read as zero.
 * ------------------------------------------------------------------ */
uint32_t d2r_d2s_checksum(const uint8_t *buf, size_t len)
{
    uint32_t sum = 0;
    if (!buf)
        return 0;
    for (size_t i = 0; i < len; i++) {
        uint8_t b = buf[i];
        if (i >= D2R_D2S_OFF_CHECKSUM && i < D2R_D2S_OFF_CHECKSUM + 4)
            b = 0;
        sum = (sum << 1) | (sum >> 31);
        sum += b;
    }
    return sum;
}

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void wr32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

int d2r_d2s_fix_checksum(uint8_t *buf, size_t len)
{
    if (!buf || len < D2R_D2S_HEADER_SIZE)
        return D2R_D2S_ERR_ARG;
    wr32le(buf + D2R_D2S_OFF_CHECKSUM, d2r_d2s_checksum(buf, len));
    return D2R_D2S_OK;
}

int d2r_d2s_verify(const uint8_t *buf, size_t len)
{
    if (!buf || len < D2R_D2S_HEADER_SIZE)
        return D2R_D2S_ERR_ARG;
    if (rd32le(buf) != 0xAA55AA55u)
        return D2R_D2S_ERR_MAGIC;
    if (rd32le(buf + D2R_D2S_OFF_VERSION) != D2R_D2S_VERSION)
        return D2R_D2S_ERR_VERSION;
    if (rd32le(buf + D2R_D2S_OFF_SIZE) != len)
        return D2R_D2S_ERR_SIZE;
    if (rd32le(buf + D2R_D2S_OFF_CHECKSUM) != d2r_d2s_checksum(buf, len))
        return D2R_D2S_ERR_CHECKSUM;
    return D2R_D2S_OK;
}

/* ------------------------------------------------------------------ *
 * Bit I/O: fields are packed LSB-first.
 * ------------------------------------------------------------------ */
typedef struct bitreader {
    const uint8_t *buf;
    size_t len;          /* bytes */
    size_t bit;          /* next bit index */
    int    eof;
} bitreader;

static uint32_t br_take(bitreader *br, unsigned nbits)
{
    uint32_t v = 0;
    if (nbits > 32) {
        br->eof = 1;
        return 0;
    }
    for (unsigned i = 0; i < nbits; i++) {
        size_t byte = br->bit >> 3;
        if (byte >= br->len) {
            br->eof = 1;
            return 0;
        }
        v |= (uint32_t)((br->buf[byte] >> (br->bit & 7)) & 1u) << i;
        br->bit++;
    }
    return v;
}

/* Consume the padding up to the next byte boundary and return it. */
static uint8_t br_align(bitreader *br)
{
    unsigned pad = (unsigned)((8 - (br->bit & 7)) & 7);
    return (uint8_t)br_take(br, pad);
}

typedef struct bitwriter {
    uint8_t *buf;        /* NULL = measure only */
    size_t   cap;        /* bytes */
    size_t   bit;
    int      overflow;
} bitwriter;

static void bw_put(bitwriter *bw, unsigned nbits, uint32_t v)
{
    if (nbits > 32) {
        bw->overflow = 1;
        return;
    }
    for (unsigned i = 0; i < nbits; i++) {
        size_t byte = bw->bit >> 3;
        if (byte >= bw->cap) {
            bw->overflow = 1;
            return;
        }
        if (bw->buf) {
            if ((bw->bit & 7) == 0)
                bw->buf[byte] = 0; /* fresh byte starts clean */
            if ((v >> i) & 1u)
                bw->buf[byte] |= (uint8_t)(1u << (bw->bit & 7));
        }
        bw->bit++;
    }
}

static void bw_align(bitwriter *bw, uint8_t pad_value)
{
    unsigned pad = (unsigned)((8 - (bw->bit & 7)) & 7);
    bw_put(bw, pad, pad_value);
}

static void bw_bytes(bitwriter *bw, const void *p, size_t n)
{
    const uint8_t *src = p;
    for (size_t i = 0; i < n; i++)
        bw_put(bw, 8, src[i]);
}

/* ------------------------------------------------------------------ *
 * Schema
 * ------------------------------------------------------------------ */
const d2r_d2s_stat_def *d2r_d2s_schema_find(const d2r_d2s_stat_schema *s,
                                            uint32_t id)
{
    if (!s || !s->defs || id >= D2R_D2S_STAT_ID_END)
        return NULL;
    /* Tables built from ItemStatCost.txt are dense: try the direct slot. */
    if (id < s->count && s->defs[id].id == id)
        return &s->defs[id];
    for (uint32_t i = 0; i < s->count; i++)
        if (s->defs[i].id == id)
            return &s->defs[i];
    return NULL;
}

unsigned d2r_d2s_default_chain(uint32_t id)
{
    switch (id) {
    case 17: /* item_maxdamage_percent + item_mindamage_percent */
    case 48: /* firemindam + firemaxdam */
    case 50: /* lightmindam + lightmaxdam */
    case 52: /* magicmindam + magicmaxdam */
        return 2;
    case 54: /* coldmindam + coldmaxdam + coldlength */
    case 57: /* poisonmindam + poisonmaxdam + poisonlength */
        return 3;
    default:
        return 1;
    }
}

const d2r_d2s_stat *d2r_d2s_stat_find(const d2r_d2s_doc *doc, uint32_t id)
{
    if (!doc)
        return NULL;
    for (uint32_t i = 0; i < doc->stat_count; i++)
        if (doc->stats[i].id == id)
            return &doc->stats[i];
    return NULL;
}

/* Field `col` (0-based) of the tab-separated line [p, end) into out. */
static void tsv_field(const char *p, const char *end, int col, char *out,
                      size_t cap)
{
    size_t n = 0;
    for (int c = 0; c < col && p < end; p++)
        if (*p == '\t')
            c++;
    while (p < end && *p != '\t' && *p != '\r' && n + 1 < cap)
        out[n++] = *p++;
    out[n] = '\0';
}

static int tsv_col(const char *hdr, const char *end, const char *name)
{
    size_t nl = strlen(name);
    int col = 0;
    for (const char *p = hdr; p <= end; col++) {
        const char *f = p;
        while (p < end && *p != '\t' && *p != '\r')
            p++;
        if ((size_t)(p - f) == nl && memcmp(f, name, nl) == 0)
            return col;
        if (p >= end || *p != '\t')
            break;
        p++;
    }
    return -1;
}

static int parse_uint(const char *s, long lo, long hi, long *out)
{
    char *e;
    long v;
    if (!*s)
        return 0;
    v = strtol(s, &e, 10);
    if (*e || v < lo || v > hi)
        return 0;
    *out = v;
    return 1;
}

int d2r_d2s_schema_from_isc(const char *txt, size_t len,
                            d2r_d2s_stat_def **defs_out, uint32_t *count_out)
{
    if (!txt || !defs_out || !count_out)
        return D2R_D2S_ERR_ARG;
    *defs_out = NULL;
    *count_out = 0;

    const char *end = txt + len;
    const char *hdr_end = memchr(txt, '\n', len);
    if (!hdr_end)
        return D2R_D2S_ERR_TRUNCATED;
    int c_id = tsv_col(txt, hdr_end, "ID");
    int c_csv = tsv_col(txt, hdr_end, "CSvBits");
    int c_csvs = tsv_col(txt, hdr_end, "CSvSigned");
    int c_vs = tsv_col(txt, hdr_end, "ValShift");
    int c_sb = tsv_col(txt, hdr_end, "Save Bits");
    int c_sa = tsv_col(txt, hdr_end, "Save Add");
    int c_sp = tsv_col(txt, hdr_end, "Save Param Bits");
    if (c_id < 0 || c_csv < 0 || c_sb < 0 || c_sa < 0 || c_sp < 0)
        return D2R_D2S_ERR_SCHEMA;

    /* Dense table indexed by id: max id is < 0x1FF by construction. */
    d2r_d2s_stat_def *defs = calloc(D2R_D2S_STAT_ID_END, sizeof(*defs));
    if (!defs)
        return D2R_D2S_ERR_NOMEM;
    for (uint32_t i = 0; i < D2R_D2S_STAT_ID_END; i++)
        defs[i].id = 0xFFFF; /* hole */

    uint32_t max_id = 0;
    int any = 0;
    const char *p = hdr_end + 1;
    while (p < end) {
        const char *le = memchr(p, '\n', (size_t)(end - p));
        if (!le)
            le = end;
        char f[32];
        long id, v;
        tsv_field(p, le, c_id, f, sizeof(f));
        if (parse_uint(f, 0, (long)D2R_D2S_STAT_ID_END - 1, &id)) {
            d2r_d2s_stat_def *d = &defs[id];
            d->id = (uint16_t)id;
            tsv_field(p, le, c_csv, f, sizeof(f));
            d->csv_bits = parse_uint(f, 0, 32, &v) ? (uint8_t)v : 0;
            if (c_csvs >= 0) {
                tsv_field(p, le, c_csvs, f, sizeof(f));
                d->csv_signed = parse_uint(f, 0, 1, &v) ? (uint8_t)v : 0;
            }
            if (c_vs >= 0) {
                tsv_field(p, le, c_vs, f, sizeof(f));
                d->val_shift = parse_uint(f, 0, 31, &v) ? (uint8_t)v : 0;
            }
            tsv_field(p, le, c_sb, f, sizeof(f));
            d->save_bits = parse_uint(f, 0, 32, &v) ? (uint8_t)v : 0;
            tsv_field(p, le, c_sp, f, sizeof(f));
            d->save_param_bits = parse_uint(f, 0, 32, &v) ? (uint8_t)v : 0;
            tsv_field(p, le, c_sa, f, sizeof(f));
            d->save_add = parse_uint(f, -100000, 100000, &v) ? (int32_t)v : 0;
            d->chain = (uint8_t)d2r_d2s_default_chain((uint32_t)id);
            if ((uint32_t)id > max_id)
                max_id = (uint32_t)id;
            any = 1;
        }
        p = le + 1;
    }
    if (!any) {
        free(defs);
        return D2R_D2S_ERR_SCHEMA;
    }
    *defs_out = defs;
    *count_out = max_id + 1;
    return D2R_D2S_OK;
}

/* Save Bits of a fixed-field stat (defense, durability, ...). */
static int field_bits(const d2r_d2s_stat_schema *s, uint32_t id, unsigned *w)
{
    const d2r_d2s_stat_def *d = d2r_d2s_schema_find(s, id);
    if (!d || d->save_bits == 0 || d->save_bits > 32)
        return D2R_D2S_ERR_SCHEMA;
    *w = d->save_bits;
    return D2R_D2S_OK;
}

/* ------------------------------------------------------------------ *
 * Names: 7-bit characters, NUL-terminated
 * ------------------------------------------------------------------ */
static int read_name7(bitreader *br, char *out, unsigned cap)
{
    unsigned n = 0;
    for (;;) {
        uint32_t c = br_take(br, 7);
        if (br->eof)
            return D2R_D2S_ERR_BIT_EOF;
        if (c == 0)
            break;
        if (n >= cap)
            return D2R_D2S_ERR_LIMIT;
        out[n++] = (char)c;
    }
    out[n] = '\0';
    return D2R_D2S_OK;
}

static void write_name7(bitwriter *bw, const char *s)
{
    for (const char *p = s; *p; p++)
        bw_put(bw, 7, (uint8_t)*p & 0x7Fu);
    bw_put(bw, 7, 0);
}

/* ------------------------------------------------------------------ *
 * Property lists: 9-bit id, then per chained stat [param][value];
 * 0x1FF terminator.
 * ------------------------------------------------------------------ */
static int mod_layout(const d2r_d2s_stat_schema *schema, uint32_t id,
                      const d2r_d2s_stat_def *defs[D2R_D2S_MAX_CHAIN],
                      unsigned *nvals)
{
    const d2r_d2s_stat_def *d = d2r_d2s_schema_find(schema, id);
    unsigned n;
    if (!d)
        return D2R_D2S_ERR_SCHEMA;
    n = d->chain ? d->chain : 1;
    if (n > D2R_D2S_MAX_CHAIN)
        return D2R_D2S_ERR_SCHEMA;
    for (unsigned i = 0; i < n; i++) {
        defs[i] = i ? d2r_d2s_schema_find(schema, id + i) : d;
        if (!defs[i] || defs[i]->save_bits == 0 || defs[i]->save_bits > 32 ||
            defs[i]->save_param_bits > 32)
            return D2R_D2S_ERR_SCHEMA;
    }
    *nvals = n;
    return D2R_D2S_OK;
}

static int read_mod_list(bitreader *br, const d2r_d2s_stat_schema *schema,
                         d2r_d2s_mod **out, uint32_t *count_out)
{
    uint32_t cap = 0, n = 0;
    d2r_d2s_mod *mods = NULL;
    *out = NULL;
    *count_out = 0;
    for (;;) {
        const d2r_d2s_stat_def *defs[D2R_D2S_MAX_CHAIN];
        unsigned nv;
        int rc;
        uint32_t id = br_take(br, 9);
        if (br->eof) {
            free(mods);
            return D2R_D2S_ERR_BIT_EOF;
        }
        if (id == D2R_D2S_STAT_ID_END)
            break;
        if (n == cap) {
            d2r_d2s_mod *tmp;
            if (cap >= D2R_D2S_MAX_MODS) {
                free(mods);
                return D2R_D2S_ERR_LIMIT;
            }
            cap = cap ? cap * 2 : 8;
            tmp = realloc(mods, cap * sizeof(*mods));
            if (!tmp) {
                free(mods);
                return D2R_D2S_ERR_NOMEM;
            }
            mods = tmp;
        }
        /* Unknown id: an oracle must not guess where the next one begins. */
        rc = mod_layout(schema, id, defs, &nv);
        if (rc) {
            free(mods);
            return rc;
        }
        memset(&mods[n], 0, sizeof(mods[n]));
        mods[n].id = (uint16_t)id;
        mods[n].nvals = (uint8_t)nv;
        for (unsigned i = 0; i < nv; i++) {
            mods[n].param[i] = br_take(br, defs[i]->save_param_bits);
            mods[n].raw[i] = br_take(br, defs[i]->save_bits);
        }
        if (br->eof) {
            free(mods);
            return D2R_D2S_ERR_BIT_EOF;
        }
        n++;
    }
    *out = mods;
    *count_out = n;
    return D2R_D2S_OK;
}

static int write_mod_list(bitwriter *bw, const d2r_d2s_stat_schema *schema,
                          const d2r_d2s_mod *mods, uint32_t n)
{
    for (uint32_t m = 0; m < n; m++) {
        const d2r_d2s_stat_def *defs[D2R_D2S_MAX_CHAIN];
        unsigned nv;
        int rc = mod_layout(schema, mods[m].id, defs, &nv);
        if (rc)
            return rc;
        if (mods[m].nvals != nv)
            return D2R_D2S_ERR_BAD_VALUE;
        bw_put(bw, 9, mods[m].id);
        for (unsigned i = 0; i < nv; i++) {
            bw_put(bw, defs[i]->save_param_bits, mods[m].param[i]);
            bw_put(bw, defs[i]->save_bits, mods[m].raw[i]);
        }
    }
    bw_put(bw, 9, D2R_D2S_STAT_ID_END);
    return D2R_D2S_OK;
}

/* ------------------------------------------------------------------ *
 * Item records
 * ------------------------------------------------------------------ */
static void free_item(d2r_d2s_item *it)
{
    free(it->mods);
    for (unsigned i = 0; i < D2R_D2S_MAX_SET_LISTS; i++)
        free(it->set_mods[i]);
    free(it->runeword_mods);
    memset(it, 0, sizeof(*it));
}

/* Parses one record (without its socketed children). On error the
 * partially filled item is released here. */
static int parse_item_inner(bitreader *br, const d2r_d2s_stat_schema *schema,
                            const d2r_d2s_item_db *db, unsigned flags, d2r_d2s_item *it)
{
    int rc;
    unsigned w;
    d2r_d2s_item_traits traits;

    memset(&traits, 0, sizeof(traits));
    it->socket_of = 0xFFFFFFFFu;

    if (br_take(br, 16) != 0x4D4Au) /* "JM" */
        return br->eof ? D2R_D2S_ERR_BIT_EOF : D2R_D2S_ERR_ITEM;

    it->unk_bits16_19 = (uint8_t)br_take(br, 4);
    it->identified    = br_take(br, 1) & 1u;
    it->unk_bits21_26 = (uint8_t)br_take(br, 6);
    it->socketed      = br_take(br, 1) & 1u;
    it->unk_bit28     = (uint8_t)br_take(br, 1);
    it->picked_up     = br_take(br, 1) & 1u;
    it->unk_bits30_31 = (uint8_t)br_take(br, 2);
    it->ear           = br_take(br, 1) & 1u;
    it->starter       = br_take(br, 1) & 1u;
    it->unk_bits34_36 = (uint8_t)br_take(br, 3);
    it->simple        = br_take(br, 1) & 1u;
    it->ethereal      = br_take(br, 1) & 1u;
    it->unk_bit39     = (uint8_t)br_take(br, 1);
    it->personalized  = br_take(br, 1) & 1u;
    it->unk_bit41     = (uint8_t)br_take(br, 1);
    it->runeword      = br_take(br, 1) & 1u;
    it->unk_bits43_47 = (uint8_t)br_take(br, 5);
    it->version       = (uint16_t)br_take(br, 10);
    it->loc           = (uint8_t)br_take(br, 3);
    it->equip_slot    = (uint8_t)br_take(br, 4);
    it->x             = (uint8_t)br_take(br, 4);
    it->y             = (uint8_t)br_take(br, 4);
    it->store         = (uint8_t)br_take(br, 3);
    if (br->eof)
        return D2R_D2S_ERR_BIT_EOF;

    if (it->ear) {
        it->ear_class = (uint8_t)br_take(br, 3);
        it->ear_level = (uint8_t)br_take(br, 7);
        rc = read_name7(br, it->ear_name, D2R_D2S_MAX_NAME);
        if (rc)
            return rc;
    } else {
        unsigned n = 0;
        for (unsigned i = 0; i < 4; i++)
            it->code_raw[i] = (uint8_t)br_take(br, 8);
        if (br->eof)
            return D2R_D2S_ERR_BIT_EOF;
        while (n < 4 && it->code_raw[n] != ' ' && it->code_raw[n] != 0)
            n++;
        if (n == 0)
            return D2R_D2S_ERR_ITEM;
        memcpy(it->code, it->code_raw, n);
        it->code[n] = '\0';
        int known = db && db->lookup ? db->lookup(db->ud, it->code, &traits) : 0;
        if ((flags & D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS) && known != 1)
            return D2R_D2S_ERR_UNKNOWN_ITEM;
        if (traits.quest) {
            rc = field_bits(schema, D2R_D2S_STAT_QUESTDIFF, &w);
            if (rc)
                return rc;
            it->has_quest_diff = 1;
            it->quest_diff = br_take(br, w);
        }
        it->sockets_filled =
            (uint8_t)br_take(br, (it->simple || traits.quest) ? 1 : 3);
    }
    if (br->eof)
        return D2R_D2S_ERR_BIT_EOF;

    if (it->simple) {
        it->pad_bits = br_align(br);
        return br->eof ? D2R_D2S_ERR_BIT_EOF : D2R_D2S_OK;
    }
    if (it->ear)
        return D2R_D2S_ERR_ITEM; /* stock ears are always compact */

    it->uid     = br_take(br, 32);
    it->ilvl    = (uint8_t)br_take(br, 7);
    it->quality = (uint8_t)br_take(br, 4);
    if (br->eof)
        return D2R_D2S_ERR_BIT_EOF;
    if (it->quality < D2R_D2S_Q_LOW || it->quality > D2R_D2S_Q_TEMPERED)
        return D2R_D2S_ERR_BAD_VALUE;

    it->has_pictures = (uint8_t)br_take(br, 1);
    if (it->has_pictures)
        it->picture_id = (uint8_t)br_take(br, 3);
    it->is_class_specific = (uint8_t)br_take(br, 1);
    if (it->is_class_specific)
        it->automagic_id = (uint16_t)br_take(br, 11);

    switch (it->quality) {
    case D2R_D2S_Q_LOW:
        it->low_quality_id = (uint8_t)br_take(br, 3);
        break;
    case D2R_D2S_Q_SUPERIOR:
        it->superior_id = (uint8_t)br_take(br, 3);
        break;
    case D2R_D2S_Q_MAGIC:
        it->magic_prefix = (uint16_t)br_take(br, 11);
        it->magic_suffix = (uint16_t)br_take(br, 11);
        break;
    case D2R_D2S_Q_SET:
        it->set_id = (uint16_t)br_take(br, 12);
        break;
    case D2R_D2S_Q_RARE:
    case D2R_D2S_Q_CRAFT:
    case D2R_D2S_Q_TEMPERED:
        it->rare_name1 = (uint8_t)br_take(br, 8);
        it->rare_name2 = (uint8_t)br_take(br, 8);
        for (unsigned i = 0; i < 6; i++) {
            if (br_take(br, 1)) {
                it->rare_affix_present |= (uint8_t)(1u << i);
                it->rare_affix[i] = (uint16_t)br_take(br, 11);
            }
        }
        break;
    case D2R_D2S_Q_UNIQUE:
        it->unique_id = (uint16_t)br_take(br, 12);
        break;
    default: /* D2R_D2S_Q_NORMAL: no payload */
        break;
    }
    if (it->runeword) {
        it->runeword_id  = (uint16_t)br_take(br, 12);
        it->runeword_unk = (uint8_t)br_take(br, 4);
    }
    if (br->eof)
        return D2R_D2S_ERR_BIT_EOF;
    if (it->personalized) {
        rc = read_name7(br, it->personal_name, D2R_D2S_MAX_NAME);
        if (rc)
            return rc;
    }
    if (traits.tome) {
        it->has_tome = 1;
        it->tome_bits = (uint8_t)br_take(br, 5);
    }
    it->timestamp_bit = (uint8_t)br_take(br, 1);
    if (traits.armor) {
        rc = field_bits(schema, D2R_D2S_STAT_ARMORCLASS, &w);
        if (rc)
            return rc;
        it->has_defense = 1;
        it->defense = br_take(br, w);
    }
    if (traits.armor || traits.weapon) {
        rc = field_bits(schema, D2R_D2S_STAT_MAXDURABILITY, &w);
        if (rc)
            return rc;
        it->has_durability = 1;
        it->max_durability = br_take(br, w);
        if (it->max_durability > 0) {
            rc = field_bits(schema, D2R_D2S_STAT_DURABILITY, &w);
            if (rc)
                return rc;
            it->durability = br_take(br, w);
        }
    }
    if (traits.stackable) {
        it->has_quantity = 1;
        it->quantity = (uint16_t)br_take(br, 9);
    }
    if (it->socketed)
        it->total_sockets = (uint8_t)br_take(br, 4);
    if (it->quality == D2R_D2S_Q_SET)
        it->set_list_mask = (uint8_t)br_take(br, 5);
    if (br->eof)
        return D2R_D2S_ERR_BIT_EOF;

    rc = read_mod_list(br, schema, &it->mods, &it->mod_count);
    if (rc)
        return rc;
    for (unsigned i = 0; i < D2R_D2S_MAX_SET_LISTS; i++) {
        if (!(it->set_list_mask & (1u << i)))
            continue;
        rc = read_mod_list(br, schema, &it->set_mods[i], &it->set_mod_count[i]);
        if (rc)
            return rc;
    }
    if (it->runeword) {
        rc = read_mod_list(br, schema, &it->runeword_mods,
                           &it->runeword_mod_count);
        if (rc)
            return rc;
    }
    it->pad_bits = br_align(br);
    return br->eof ? D2R_D2S_ERR_BIT_EOF : D2R_D2S_OK;
}

static int parse_item(bitreader *br, const d2r_d2s_stat_schema *schema,
                      const d2r_d2s_item_db *db, unsigned flags, d2r_d2s_item *it)
{
    int rc;
    memset(it, 0, sizeof(*it));
    rc = parse_item_inner(br, schema, db, flags, it);
    if (rc)
        free_item(it);
    return rc;
}

static int write_item(bitwriter *bw, const d2r_d2s_stat_schema *schema,
                      const d2r_d2s_item *it)
{
    int rc;
    unsigned w;

    bw_put(bw, 16, 0x4D4Au);
    bw_put(bw, 4, it->unk_bits16_19);
    bw_put(bw, 1, it->identified);
    bw_put(bw, 6, it->unk_bits21_26);
    bw_put(bw, 1, it->socketed);
    bw_put(bw, 1, it->unk_bit28);
    bw_put(bw, 1, it->picked_up);
    bw_put(bw, 2, it->unk_bits30_31);
    bw_put(bw, 1, it->ear);
    bw_put(bw, 1, it->starter);
    bw_put(bw, 3, it->unk_bits34_36);
    bw_put(bw, 1, it->simple);
    bw_put(bw, 1, it->ethereal);
    bw_put(bw, 1, it->unk_bit39);
    bw_put(bw, 1, it->personalized);
    bw_put(bw, 1, it->unk_bit41);
    bw_put(bw, 1, it->runeword);
    bw_put(bw, 5, it->unk_bits43_47);
    bw_put(bw, 10, it->version);
    bw_put(bw, 3, it->loc);
    bw_put(bw, 4, it->equip_slot);
    bw_put(bw, 4, it->x);
    bw_put(bw, 4, it->y);
    bw_put(bw, 3, it->store);

    if (it->ear) {
        bw_put(bw, 3, it->ear_class);
        bw_put(bw, 7, it->ear_level);
        write_name7(bw, it->ear_name);
        if (!it->simple)
            return D2R_D2S_ERR_ITEM;
    } else {
        uint8_t raw[4];
        size_t n = strlen(it->code);
        if (n == 0 || n > 4)
            return D2R_D2S_ERR_ITEM;
        /* Keep the parsed padding bytes when they still spell this code. */
        if (memcmp(it->code_raw, it->code, n) == 0) {
            memcpy(raw, it->code_raw, 4);
        } else {
            memset(raw, ' ', 4);
            memcpy(raw, it->code, n);
        }
        bw_bytes(bw, raw, 4);
        if (it->has_quest_diff) {
            rc = field_bits(schema, D2R_D2S_STAT_QUESTDIFF, &w);
            if (rc)
                return rc;
            bw_put(bw, w, it->quest_diff);
        }
        bw_put(bw, (it->simple || it->has_quest_diff) ? 1 : 3,
               it->sockets_filled);
    }

    if (it->simple) {
        bw_align(bw, it->pad_bits);
        return D2R_D2S_OK;
    }

    bw_put(bw, 32, it->uid);
    bw_put(bw, 7, it->ilvl);
    bw_put(bw, 4, it->quality);
    bw_put(bw, 1, it->has_pictures);
    if (it->has_pictures)
        bw_put(bw, 3, it->picture_id);
    bw_put(bw, 1, it->is_class_specific);
    if (it->is_class_specific)
        bw_put(bw, 11, it->automagic_id);

    switch (it->quality) {
    case D2R_D2S_Q_LOW:
        bw_put(bw, 3, it->low_quality_id);
        break;
    case D2R_D2S_Q_SUPERIOR:
        bw_put(bw, 3, it->superior_id);
        break;
    case D2R_D2S_Q_MAGIC:
        bw_put(bw, 11, it->magic_prefix);
        bw_put(bw, 11, it->magic_suffix);
        break;
    case D2R_D2S_Q_SET:
        bw_put(bw, 12, it->set_id);
        break;
    case D2R_D2S_Q_RARE:
    case D2R_D2S_Q_CRAFT:
    case D2R_D2S_Q_TEMPERED:
        bw_put(bw, 8, it->rare_name1);
        bw_put(bw, 8, it->rare_name2);
        for (unsigned i = 0; i < 6; i++) {
            unsigned on = (it->rare_affix_present >> i) & 1u;
            bw_put(bw, 1, on);
            if (on)
                bw_put(bw, 11, it->rare_affix[i]);
        }
        break;
    case D2R_D2S_Q_UNIQUE:
        bw_put(bw, 12, it->unique_id);
        break;
    case D2R_D2S_Q_NORMAL:
        break;
    default:
        return D2R_D2S_ERR_BAD_VALUE;
    }

    if (it->runeword) {
        bw_put(bw, 12, it->runeword_id);
        bw_put(bw, 4, it->runeword_unk);
    }
    if (it->personalized)
        write_name7(bw, it->personal_name);
    if (it->has_tome)
        bw_put(bw, 5, it->tome_bits);
    bw_put(bw, 1, it->timestamp_bit);
    if (it->has_defense) {
        rc = field_bits(schema, D2R_D2S_STAT_ARMORCLASS, &w);
        if (rc)
            return rc;
        bw_put(bw, w, it->defense);
    }
    if (it->has_durability) {
        rc = field_bits(schema, D2R_D2S_STAT_MAXDURABILITY, &w);
        if (rc)
            return rc;
        bw_put(bw, w, it->max_durability);
        if (it->max_durability > 0) {
            rc = field_bits(schema, D2R_D2S_STAT_DURABILITY, &w);
            if (rc)
                return rc;
            bw_put(bw, w, it->durability);
        }
    }
    if (it->has_quantity)
        bw_put(bw, 9, it->quantity);
    if (it->socketed)
        bw_put(bw, 4, it->total_sockets);
    if (it->quality == D2R_D2S_Q_SET)
        bw_put(bw, 5, it->set_list_mask);

    rc = write_mod_list(bw, schema, it->mods, it->mod_count);
    if (rc)
        return rc;
    if (it->quality == D2R_D2S_Q_SET) {
        for (unsigned i = 0; i < D2R_D2S_MAX_SET_LISTS; i++) {
            if (!(it->set_list_mask & (1u << i)))
                continue;
            rc = write_mod_list(bw, schema, it->set_mods[i],
                                it->set_mod_count[i]);
            if (rc)
                return rc;
        }
    }
    if (it->runeword) {
        rc = write_mod_list(bw, schema, it->runeword_mods,
                            it->runeword_mod_count);
        if (rc)
            return rc;
    }
    bw_align(bw, it->pad_bits);
    return D2R_D2S_OK;
}

/* Growable item array; takes ownership of the item's heap lists. */
typedef struct item_array {
    d2r_d2s_item *v;
    uint32_t n, cap;
} item_array;

static int ia_push_move(item_array *a, d2r_d2s_item *it)
{
    if (a->n == a->cap) {
        uint32_t ncap = a->cap ? a->cap * 2 : 16;
        d2r_d2s_item *nv;
        if (a->n >= D2R_D2S_MAX_ITEMS) {
            free_item(it);
            return D2R_D2S_ERR_LIMIT;
        }
        nv = realloc(a->v, ncap * sizeof(*nv));
        if (!nv) {
            free_item(it);
            return D2R_D2S_ERR_NOMEM;
        }
        a->v = nv;
        a->cap = ncap;
    }
    a->v[a->n++] = *it;
    memset(it, 0, sizeof(*it));
    return D2R_D2S_OK;
}

/* One top-level item plus its socketed children. */
static int parse_item_tree(bitreader *br, const d2r_d2s_stat_schema *schema,
                           const d2r_d2s_item_db *db, unsigned flags, item_array *ia)
{
    d2r_d2s_item it;
    uint32_t parent = ia->n, kids;
    int rc = parse_item(br, schema, db, flags, &it);
    if (rc)
        return rc;
    kids = it.simple ? 0 : it.sockets_filled;
    rc = ia_push_move(ia, &it);
    for (uint32_t s = 0; !rc && s < kids; s++) {
        rc = parse_item(br, schema, db, flags, &it);
        if (!rc) {
            it.socket_of = parent;
            rc = ia_push_move(ia, &it);
        }
    }
    return rc;
}

/* "JM" + u16 top-level count + item trees. */
static int parse_item_list(bitreader *br, const d2r_d2s_stat_schema *schema,
                           const d2r_d2s_item_db *db, unsigned flags, item_array *ia)
{
    uint32_t n;
    if (br_take(br, 16) != 0x4D4Au)
        return br->eof ? D2R_D2S_ERR_BIT_EOF : D2R_D2S_ERR_MAGIC;
    n = br_take(br, 16);
    if (br->eof)
        return D2R_D2S_ERR_BIT_EOF;
    if (n > D2R_D2S_MAX_ITEMS)
        return D2R_D2S_ERR_LIMIT;
    for (uint32_t i = 0; i < n; i++) {
        int rc = parse_item_tree(br, schema, db, flags, ia);
        if (rc)
            return rc;
    }
    return D2R_D2S_OK;
}

/* Writes item trees starting at items[*i]; returns the number written. */
static int write_item_tree(bitwriter *bw, const d2r_d2s_stat_schema *schema,
                           const d2r_d2s_item *items, uint32_t n, uint32_t *i)
{
    const d2r_d2s_item *p = &items[*i];
    uint32_t kids = p->simple ? 0 : p->sockets_filled;
    int rc = write_item(bw, schema, p);
    if (rc)
        return rc;
    (*i)++;
    for (uint32_t s = 0; s < kids; s++, (*i)++) {
        if (*i >= n)
            return D2R_D2S_ERR_ITEM; /* parent claims more children */
        rc = write_item(bw, schema, &items[*i]);
        if (rc)
            return rc;
    }
    return D2R_D2S_OK;
}

static int count_trees(const d2r_d2s_item *items, uint32_t n, uint32_t *out)
{
    uint32_t i = 0, trees = 0;
    while (i < n) {
        uint32_t kids = items[i].simple ? 0 : items[i].sockets_filled;
        i += 1 + kids;
        trees++;
    }
    if (i != n)
        return D2R_D2S_ERR_ITEM;
    if (trees > 0xFFFF)
        return D2R_D2S_ERR_LIMIT;
    *out = trees;
    return D2R_D2S_OK;
}

static int write_item_list(bitwriter *bw, const d2r_d2s_stat_schema *schema,
                           const d2r_d2s_item *items, uint32_t n)
{
    uint32_t trees, i = 0;
    int rc = count_trees(items, n, &trees);
    if (rc)
        return rc;
    bw_put(bw, 16, 0x4D4Au);
    bw_put(bw, 16, trees);
    while (i < n) {
        rc = write_item_tree(bw, schema, items, n, &i);
        if (rc)
            return rc;
    }
    return D2R_D2S_OK;
}

/* ------------------------------------------------------------------ *
 * Byte-level helpers
 * ------------------------------------------------------------------ */
static int rd_bytes(bitreader *br, void *out, size_t n)
{
    size_t byte = br->bit / 8;
    if ((br->bit & 7) || byte > br->len || n > br->len - byte) {
        br->eof = 1;
        return D2R_D2S_ERR_TRUNCATED;
    }
    if (out)
        memcpy(out, br->buf + byte, n);
    br->bit += n * 8;
    return D2R_D2S_OK;
}

static int expect_tag(bitreader *br, const char *tag)
{
    uint8_t got[2];
    int rc = rd_bytes(br, got, 2);
    if (rc)
        return rc;
    if (got[0] != (uint8_t)tag[0] || got[1] != (uint8_t)tag[1])
        return D2R_D2S_ERR_MAGIC;
    return D2R_D2S_OK;
}

/* ------------------------------------------------------------------ *
 * Header
 * ------------------------------------------------------------------ */
static void parse_header(const uint8_t *buf, d2r_d2s_header *h)
{
    h->magic = rd32le(buf + 0x00);
    h->version = rd32le(buf + D2R_D2S_OFF_VERSION);
    h->file_size = rd32le(buf + D2R_D2S_OFF_SIZE);
    h->checksum = rd32le(buf + D2R_D2S_OFF_CHECKSUM);
    h->active_weapon = rd32le(buf + 0x10);
    memcpy(h->name_raw, buf + 0x14, D2R_D2S_NAME_LEN);
    memcpy(h->name, buf + 0x14, D2R_D2S_NAME_LEN);
    h->name[D2R_D2S_NAME_LEN] = '\0';
    h->status       = buf[0x24];
    h->progression  = buf[0x25];
    memcpy(h->unknown_26, buf + 0x26, 2);
    h->cls          = buf[0x28];
    memcpy(h->unknown_29, buf + 0x29, 2);
    h->level        = buf[0x2B];
    memcpy(h->unknown_2c, buf + 0x2C, 4);
    h->timestamp = rd32le(buf + 0x30);
    memcpy(h->unknown_34, buf + 0x34, 4);
    memcpy(h->hotkeys, buf + 0x38, 64);
    h->mouse_l = rd32le(buf + 0x78);
    h->mouse_r = rd32le(buf + 0x7C);
    h->mouse_l_sw = rd32le(buf + 0x80);
    h->mouse_r_sw = rd32le(buf + 0x84);
    memcpy(h->menu_appearance, buf + 0x88, 32);
    memcpy(h->difficulty, buf + 0xA8, 3);
    h->map_id = rd32le(buf + 0xAB);
    memcpy(h->unknown_af, buf + 0xAF, 2);
    h->merc_dead = (uint16_t)(buf[0xB1] | (buf[0xB2] << 8));
    h->merc_seed = rd32le(buf + 0xB3);
    h->merc_name_id = (uint16_t)(buf[0xB7] | (buf[0xB8] << 8));
    h->merc_type = (uint16_t)(buf[0xB9] | (buf[0xBA] << 8));
    h->merc_xp = rd32le(buf + 0xBB);
    memcpy(h->unknown_bf, buf + 0xBF, 144);
    memcpy(h->quest_tag, buf + D2R_D2S_OFF_QUESTS, 10);
    memcpy(h->quest, buf + D2R_D2S_OFF_QUESTS + 10, sizeof(h->quest));
    memcpy(h->waypoint_tag, buf + D2R_D2S_OFF_WAYPOINTS, 8);
    memcpy(h->waypoint, buf + D2R_D2S_OFF_WAYPOINTS + 8, sizeof(h->waypoint));
    h->waypoint_trailer = buf[D2R_D2S_OFF_WP_TRAILER];
    memcpy(h->npc_tag, buf + D2R_D2S_OFF_NPC, 2);
    memcpy(h->npc, buf + D2R_D2S_OFF_NPC + 2, D2R_D2S_NPC_BLOCK);
}

static void write_header(bitwriter *bw, const d2r_d2s_header *h,
                         uint32_t total_len)
{
    uint8_t b[D2R_D2S_HEADER_SIZE];
    uint8_t name[D2R_D2S_NAME_LEN];
    size_t nl = 0;

    while (nl < D2R_D2S_NAME_LEN && h->name[nl])
        nl++;

    /* name_raw keeps bytes after the NUL; use it when it matches `name`. */
    if (memcmp(h->name_raw, h->name, nl) == 0 &&
        (nl == D2R_D2S_NAME_LEN || h->name_raw[nl] == 0)) {
        memcpy(name, h->name_raw, D2R_D2S_NAME_LEN);
    } else {
        memset(name, 0, sizeof(name));
        memcpy(name, h->name, nl);
    }

    memset(b, 0, sizeof(b));
    wr32le(b + 0x00, h->magic);
    wr32le(b + D2R_D2S_OFF_VERSION, h->version);
    wr32le(b + D2R_D2S_OFF_SIZE, total_len);
    wr32le(b + D2R_D2S_OFF_CHECKSUM, h->checksum);
    wr32le(b + 0x10, h->active_weapon);
    memcpy(b + 0x14, name, D2R_D2S_NAME_LEN);
    b[0x24] = h->status;
    b[0x25] = h->progression;
    memcpy(b + 0x26, h->unknown_26, 2);
    b[0x28] = h->cls;
    memcpy(b + 0x29, h->unknown_29, 2);
    b[0x2B] = h->level;
    memcpy(b + 0x2C, h->unknown_2c, 4);
    wr32le(b + 0x30, h->timestamp);
    memcpy(b + 0x34, h->unknown_34, 4);
    memcpy(b + 0x38, h->hotkeys, 64);
    wr32le(b + 0x78, h->mouse_l);
    wr32le(b + 0x7C, h->mouse_r);
    wr32le(b + 0x80, h->mouse_l_sw);
    wr32le(b + 0x84, h->mouse_r_sw);
    memcpy(b + 0x88, h->menu_appearance, 32);
    memcpy(b + 0xA8, h->difficulty, 3);
    wr32le(b + 0xAB, h->map_id);
    memcpy(b + 0xAF, h->unknown_af, 2);
    b[0xB1] = (uint8_t)h->merc_dead;
    b[0xB2] = (uint8_t)(h->merc_dead >> 8);
    wr32le(b + 0xB3, h->merc_seed);
    b[0xB7] = (uint8_t)h->merc_name_id;
    b[0xB8] = (uint8_t)(h->merc_name_id >> 8);
    b[0xB9] = (uint8_t)h->merc_type;
    b[0xBA] = (uint8_t)(h->merc_type >> 8);
    wr32le(b + 0xBB, h->merc_xp);
    memcpy(b + 0xBF, h->unknown_bf, 144);
    memcpy(b + D2R_D2S_OFF_QUESTS, h->quest_tag, 10);
    memcpy(b + D2R_D2S_OFF_QUESTS + 10, h->quest, sizeof(h->quest));
    memcpy(b + D2R_D2S_OFF_WAYPOINTS, h->waypoint_tag, 8);
    memcpy(b + D2R_D2S_OFF_WAYPOINTS + 8, h->waypoint, sizeof(h->waypoint));
    b[D2R_D2S_OFF_WP_TRAILER] = h->waypoint_trailer;
    memcpy(b + D2R_D2S_OFF_NPC, h->npc_tag, 2);
    memcpy(b + D2R_D2S_OFF_NPC + 2, h->npc, D2R_D2S_NPC_BLOCK);
    bw_bytes(bw, b, sizeof(b));
}

/* ------------------------------------------------------------------ *
 * Parse
 * ------------------------------------------------------------------ */
static int parse_body(bitreader *br, const d2r_d2s_stat_schema *schema,
                      const d2r_d2s_item_db *db, int strict, unsigned flags,
                      d2r_d2s_doc *doc)
{
    int rc;
    item_array ia;

    /* --- "gf" stats --- */
    rc = expect_tag(br, "gf");
    if (rc)
        return rc;
    for (uint32_t cap = 0;;) {
        uint32_t id = br_take(br, 9);
        const d2r_d2s_stat_def *def;
        if (br->eof)
            return D2R_D2S_ERR_BIT_EOF;
        if (id == D2R_D2S_STAT_ID_END)
            break;
        if (doc->stat_count == cap) {
            d2r_d2s_stat *tmp;
            if (cap >= D2R_D2S_MAX_STATS)
                return D2R_D2S_ERR_LIMIT;
            cap = cap ? cap * 2 : 16;
            tmp = realloc(doc->stats, cap * sizeof(*tmp));
            if (!tmp)
                return D2R_D2S_ERR_NOMEM;
            doc->stats = tmp;
        }
        def = d2r_d2s_schema_find(schema, id);
        if (!def || def->csv_bits == 0 || def->csv_bits > 32)
            return D2R_D2S_ERR_SCHEMA;
        doc->stats[doc->stat_count].id = (uint16_t)id;
        doc->stats[doc->stat_count].value = (int32_t)br_take(br, def->csv_bits);
        if (br->eof)
            return D2R_D2S_ERR_BIT_EOF;
        doc->stat_count++;
    }
    doc->stat_pad_bits = br_align(br);

    /* --- "if" skills --- */
    rc = expect_tag(br, "if");
    if (!rc)
        rc = rd_bytes(br, doc->ch.skills, D2R_D2S_SKILL_SLOTS);
    if (rc)
        return rc;

    /* --- main items --- */
    memset(&ia, 0, sizeof(ia));
    rc = parse_item_list(br, schema, db, flags, &ia);
    doc->items = ia.v;
    doc->item_count = ia.n;
    if (rc)
        return rc;

    /* --- corpse: "JM" + u16 count [+ 12 bytes + JM list] --- */
    {
        uint8_t cnt[2];
        rc = expect_tag(br, "JM");
        if (!rc)
            rc = rd_bytes(br, cnt, 2);
        if (rc)
            return rc;
        doc->corpse_count = (uint16_t)(cnt[0] | (cnt[1] << 8));
        if (doc->corpse_count > 1)
            return D2R_D2S_ERR_LIMIT;
        if (doc->corpse_count) {
            rc = rd_bytes(br, doc->corpse_unknown, 12);
            if (rc)
                return rc;
            memset(&ia, 0, sizeof(ia));
            rc = parse_item_list(br, schema, db, flags, &ia);
            doc->corpse_items = ia.v;
            doc->corpse_item_count = ia.n;
            if (rc)
                return rc;
        }
    }

    /* --- expansion tail: "jf" [merc JM list] "kf" golem --- */
    if (doc->hdr.status & 0x20) {
        uint8_t flag;
        doc->has_expansion_tail = 1;
        rc = expect_tag(br, "jf");
        if (rc)
            return rc;
        if (doc->hdr.merc_seed != 0) {
            memset(&ia, 0, sizeof(ia));
            rc = parse_item_list(br, schema, db, flags, &ia);
            doc->merc_items = ia.v;
            doc->merc_item_count = ia.n;
            if (rc)
                return rc;
        }
        rc = expect_tag(br, "kf");
        if (!rc)
            rc = rd_bytes(br, &flag, 1);
        if (rc)
            return rc;
        if (flag > 1)
            return D2R_D2S_ERR_BAD_VALUE;
        doc->has_golem = flag;
        if (flag) {
            memset(&ia, 0, sizeof(ia));
            rc = parse_item_tree(br, schema, db, flags, &ia);
            doc->golem_items = ia.v;
            doc->golem_item_count = ia.n;
            if (rc)
                return rc;
        }
    }

    if (strict && br->bit != br->len * 8)
        return D2R_D2S_ERR_SIZE; /* trailing bytes the game would not write */
    return D2R_D2S_OK;
}

int d2r_d2s_parse(const uint8_t *buf, size_t len,
                  const d2r_d2s_stat_schema *schema,
                  const d2r_d2s_item_db *db,
                  int strict, d2r_d2s_doc *doc)
{
    return d2r_d2s_parse_ex(buf, len, schema, db, strict, 0, doc);
}

int d2r_d2s_parse_ex(const uint8_t *buf, size_t len,
                  const d2r_d2s_stat_schema *schema,
                  const d2r_d2s_item_db *db,
                  int strict, unsigned flags, d2r_d2s_doc *doc)
{
    bitreader br;
    int rc;

    if (!doc)
        return D2R_D2S_ERR_ARG;
    memset(doc, 0, sizeof(*doc));
    if (flags & ~D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS)
        return D2R_D2S_ERR_ARG;
    if (!buf || len < D2R_D2S_HEADER_SIZE)
        return D2R_D2S_ERR_ARG;
    if (len > (size_t)0x7FFFFF00u) /* keep bit math comfortably in range */
        return D2R_D2S_ERR_ARG;

    parse_header(buf, &doc->hdr);
    if (strict) {
        rc = d2r_d2s_verify(buf, len);
        if (rc)
            return rc;
        if (doc->hdr.npc_tag[0] != 'w' || doc->hdr.npc_tag[1] != '4')
            return D2R_D2S_ERR_MAGIC;
    }

    br.buf = buf;
    br.len = len;
    br.bit = (size_t)D2R_D2S_HEADER_SIZE * 8u;
    br.eof = 0;
    return parse_body(&br, schema, db, strict, flags, doc);
}

/* ------------------------------------------------------------------ *
 * Serialize
 * ------------------------------------------------------------------ */
static int write_doc(bitwriter *bw, const d2r_d2s_doc *doc,
                     const d2r_d2s_stat_schema *schema, uint32_t total_len)
{
    int rc;

    write_header(bw, &doc->hdr, total_len);

    bw_bytes(bw, "gf", 2);
    for (uint32_t i = 0; i < doc->stat_count; i++) {
        const d2r_d2s_stat_def *def =
            d2r_d2s_schema_find(schema, doc->stats[i].id);
        if (!def || def->csv_bits == 0 || def->csv_bits > 32)
            return D2R_D2S_ERR_SCHEMA;
        bw_put(bw, 9, doc->stats[i].id);
        bw_put(bw, def->csv_bits, (uint32_t)doc->stats[i].value);
    }
    bw_put(bw, 9, D2R_D2S_STAT_ID_END);
    bw_align(bw, doc->stat_pad_bits);

    bw_bytes(bw, "if", 2);
    bw_bytes(bw, doc->ch.skills, D2R_D2S_SKILL_SLOTS);

    rc = write_item_list(bw, schema, doc->items, doc->item_count);
    if (rc)
        return rc;

    if (doc->corpse_count > 1)
        return D2R_D2S_ERR_LIMIT;
    bw_bytes(bw, "JM", 2);
    bw_put(bw, 16, doc->corpse_count);
    if (doc->corpse_count) {
        bw_bytes(bw, doc->corpse_unknown, 12);
        rc = write_item_list(bw, schema, doc->corpse_items,
                             doc->corpse_item_count);
        if (rc)
            return rc;
    } else if (doc->corpse_item_count) {
        return D2R_D2S_ERR_ITEM;
    }

    if (doc->hdr.status & 0x20) {
        uint8_t flag = doc->has_golem ? 1 : 0;
        bw_bytes(bw, "jf", 2);
        if (doc->hdr.merc_seed != 0) {
            rc = write_item_list(bw, schema, doc->merc_items,
                                 doc->merc_item_count);
            if (rc)
                return rc;
        } else if (doc->merc_item_count) {
            return D2R_D2S_ERR_ITEM; /* merc items need a merc */
        }
        bw_bytes(bw, "kf", 2);
        bw_bytes(bw, &flag, 1);
        if (flag) {
            uint32_t i = 0;
            if (doc->golem_item_count == 0)
                return D2R_D2S_ERR_ITEM;
            rc = write_item_tree(bw, schema, doc->golem_items,
                                 doc->golem_item_count, &i);
            if (rc)
                return rc;
            if (i != doc->golem_item_count)
                return D2R_D2S_ERR_ITEM;
        }
    } else if (doc->merc_item_count || doc->has_golem) {
        return D2R_D2S_ERR_ITEM; /* classic saves have no merc/golem */
    }
    return bw->overflow ? D2R_D2S_ERR_TRUNCATED : D2R_D2S_OK;
}

int d2r_d2s_measure(const d2r_d2s_doc *doc, const d2r_d2s_stat_schema *schema,
                    size_t *len_out)
{
    bitwriter bw = { NULL, (size_t)-1, 0, 0 };
    int rc;
    if (!doc || !len_out)
        return D2R_D2S_ERR_ARG;
    *len_out = 0;
    rc = write_doc(&bw, doc, schema, 0);
    if (rc)
        return rc;
    *len_out = (bw.bit + 7) / 8;
    return D2R_D2S_OK;
}

int d2r_d2s_save(const d2r_d2s_doc *doc, const d2r_d2s_stat_schema *schema,
                 uint8_t *buf, size_t cap, size_t *written)
{
    size_t need;
    int rc;
    if (!doc || !buf || !written)
        return D2R_D2S_ERR_ARG;
    *written = 0;
    rc = d2r_d2s_measure(doc, schema, &need);
    if (rc)
        return rc;
    if (cap < need || need > 0xFFFFFFFFu)
        return D2R_D2S_ERR_TRUNCATED;
    bitwriter bw = { buf, need, 0, 0 };
    rc = write_doc(&bw, doc, schema, (uint32_t)need);
    if (rc)
        return rc;
    *written = need;
    return D2R_D2S_OK;
}

/* ------------------------------------------------------------------ *
 * Free
 * ------------------------------------------------------------------ */
static void free_items(d2r_d2s_item *v, uint32_t n)
{
    if (!v)
        return;
    for (uint32_t i = 0; i < n; i++)
        free_item(&v[i]);
    free(v);
}

void d2r_d2s_free(d2r_d2s_doc *doc)
{
    if (!doc)
        return;
    free_items(doc->items, doc->item_count);
    free_items(doc->corpse_items, doc->corpse_item_count);
    free_items(doc->merc_items, doc->merc_item_count);
    free_items(doc->golem_items, doc->golem_item_count);
    free(doc->stats);
    memset(doc, 0, sizeof(*doc));
}
