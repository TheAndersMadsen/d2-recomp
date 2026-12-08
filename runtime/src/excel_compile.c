/* d2r/excel_compile.c — schema-driven Diablo II excel .txt → .bin compiler.
 *
 * Implements the D2Common compile driver recovered at Game.exe 0x006122F0
 * (docs/fleet/D2COMMON_SCHEMA.md): explicit per-table stride, ordered
 * column descriptors, typed field writes, linker-backed code/string
 * columns, custom type-23/25 writers, and the u32-count cache layout of
 * writer 0x006121F0.
 *
 * House style (cf. tbl.c/d2pal.c): error enum, every write bounds-checked
 * against the borrowed output buffer, schema geometry validated up front,
 * no allocation, deterministic. The only mutable statics are the env-less
 * fallback pools (see below); production callers wire d2r_xc_env and the
 * compiler itself is reentrant.
 *
 * Symbol note: all link/callback VAs below are preferred-image VAs of the
 * 1.14d binary (base 0x00400000), kept verbatim so the registry matches
 * the recovered descriptors one-for-one.
 */
#include "d2r/excel_compile.h"

#include <string.h>

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */

const char *d2r_xc_errstr(int err) {
    switch (err) {
    case D2R_XC_OK:         return "ok";
    case D2R_XC_ERR_ARG:    return "bad argument";
    case D2R_XC_ERR_SCHEMA: return "descriptor inconsistent with stride";
    case D2R_XC_ERR_TRUNCATED: return "output buffer too small";
    default:                return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Small helpers
 * ------------------------------------------------------------------ */

static size_t xc_strlen(const char *s) {
    size_t n = 0;
    if (s == NULL) return 0;
    while (s[n] != '\0') n++;
    return n;
}

/* Case-insensitive comparison on plain header names (the exe binds
 * headers through a case-insensitive comparator, 0x00413590). */
static int xc_ieq(const char *a, const char *b) {
    if (a == NULL || b == NULL) return a == b;
    while (*a != '\0' && *b != '\0') {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* Decimal parse of a txt cell — the exe's recovered fold conversion
 * (record compiler FUN_006bd780, numeric case 0x006bde15..0x006bde31):
 * acc = 0; for EVERY byte up to the NUL — no whitespace skip, no digit
 * filter, no '+' rule — acc = acc*10 + (signed char)c - '0' in 32-bit
 * wraparound; a single leading '-' negates the whole fold
 * (0x006bde39/0x006bde3e). Empty cells fold to 0, " " to -16, " 12" to
 * -1588. Width truncation happens per write, so "-1" stores as
 * 0xFF/0xFFFF exactly like the engine's byte copies. Adopted from the
 * acceptance harness (x_fold) after the fold census
 * (tests/glm_wave2/excel_microdigs_test.py: 279,724 numeric-bound cells
 * across the 36 tables) proved exactly seven ' ' cells read differently
 * from an atol-style scan — misc TMogMin/TMogMax + skills scroll, the
 * last two excel→bin residuals; the acceptance is 36/36 bit-exact with
 * the registry schemas alone. */
static int32_t xc_fold(const char *s) {
    uint32_t acc = 0;
    int neg = 0;
    if (s == NULL) return 0;
    if (*s == '-') {
        neg = 1;
        s++;
    }
    while (*s != '\0') {
        acc = acc * 10u + (uint32_t)((int8_t)*s++ - '0');
    }
    if (neg) acc = 0u - acc;
    return (int32_t)acc;
}

static uint32_t xc_miss_of(void) {
    /* Per-pool miss defaults live in the env; the built-in fallback pool
     * and env-less callers use the all-ones default. */
    return 0xFFFFFFFFu;
}

/* ------------------------------------------------------------------ *
 * Built-in fallback pool (env == NULL path)
 *
 * Bounded static store so authored fixtures compile without wiring an
 * env: 8 pools x 128 keys x 24 chars, first-registration-wins, linear
 * search. The acceptance harness does not use this path.
 * ------------------------------------------------------------------ */
#define XC_FB_LINKS 8u
#define XC_FB_KEYS 128u
#define XC_FB_KEYLEN 24u

typedef struct xc_fb_pool {
    uint32_t link;
    uint16_t count;
    char keys[XC_FB_KEYS][XC_FB_KEYLEN];
} xc_fb_pool;

static xc_fb_pool k_fb[XC_FB_LINKS];

static xc_fb_pool *xc_fb_pool_of(uint32_t link) {
    uint32_t i;
    for (i = 0; i < XC_FB_LINKS; i++) {
        if (k_fb[i].link == link) return &k_fb[i];
        if (k_fb[i].count == 0 && k_fb[i].link == 0) {
            k_fb[i].link = link;
            return &k_fb[i];
        }
    }
    return NULL;
}

static uint32_t xc_fb_lookup(void *ud, uint32_t link, const char *key) {
    xc_fb_pool *p = xc_fb_pool_of(link);
    uint16_t i;
    (void)ud;
    if (p == NULL || key == NULL) return xc_miss_of();
    for (i = 0; i < p->count; i++) {
        if (strncmp(p->keys[i], key, XC_FB_KEYLEN) == 0) return i;
    }
    return xc_miss_of();
}

static uint32_t xc_fb_reg(void *ud, uint32_t link, const char *key) {
    xc_fb_pool *p = xc_fb_pool_of(link);
    uint16_t i;
    (void)ud;
    if (p == NULL || key == NULL) return 0xFFFFu;
    for (i = 0; i < p->count; i++) {
        if (strncmp(p->keys[i], key, XC_FB_KEYLEN) == 0) return i;
    }
    if (p->count >= XC_FB_KEYS) return 0xFFFFu;
    strncpy(p->keys[p->count], key, XC_FB_KEYLEN - 1);
    p->keys[p->count][XC_FB_KEYLEN - 1] = '\0';
    return p->count++;
}

/* Registration through a caller env degrades to the fallback when the
 * env lacks a reg callback (type 17 columns then still compile). */
static uint32_t xc_reg_key(const d2r_xc_env *env, uint32_t link,
                           const char *key) {
    if (env != NULL && env->reg != NULL) return env->reg(env->ud, link, key);
    return xc_fb_reg(NULL, link, key);
}

static uint32_t xc_lookup_key(const d2r_xc_env *env, uint32_t link,
                              const char *key) {
    if (env != NULL && env->lookup != NULL)
        return env->lookup(env->ud, link, key);
    return xc_fb_lookup(NULL, link, key);
}

/* ------------------------------------------------------------------ *
 * Schema validation and header binding
 * ------------------------------------------------------------------ */

static int xc_validate(const d2r_xc_schema *s) {
    const d2r_xc_col *c;
    if (s == NULL || s->name == NULL || s->cols == NULL || s->stride == 0)
        return D2R_XC_ERR_ARG;
    for (c = s->cols; c->type != 0; c++) {
        if (c->name == NULL || c->type > 26) return D2R_XC_ERR_SCHEMA;
        if (c->type == 23) { /* selector-callback: no width contract */
            if (c->off >= s->stride) return D2R_XC_ERR_SCHEMA;
            continue;
        }
        if (c->width == 0) return D2R_XC_ERR_SCHEMA;
        if (c->type == 26) {
            /* destination byte is base + aux/8 (bit aux%8) */
            if ((uint32_t)c->off + c->aux / 8u >= s->stride)
                return D2R_XC_ERR_SCHEMA;
            continue;
        }
        if ((uint32_t)c->off + (uint32_t)c->width > s->stride)
            return D2R_XC_ERR_SCHEMA;
    }
    return D2R_XC_OK;
}

/* The LoD marker row: first cell exactly "Expansion". */
static int xc_is_expansion_row(const d2r_xc_row *r) {
    return r->cells != NULL && r->ncells >= 1 && r->cells[0] != NULL &&
           strcmp(r->cells[0], "Expansion") == 0;
}

uint32_t d2r_xc_record_count(const d2r_xc_table *t) {
    uint32_t i, kept = 0;
    if (t == NULL || t->rows == NULL) return 0;
    for (i = 0; i < t->nrows; i++) {
        if (!xc_is_expansion_row(&t->rows[i])) kept++;
    }
    return kept;
}

static int xc_bind_header(const d2r_xc_table *t, const char *name) {
    uint16_t i;
    for (i = 0; i < t->nheaders; i++) {
        if (t->headers[i] != NULL && xc_ieq(t->headers[i], name)) return i;
    }
    return -1;
}

/* ------------------------------------------------------------------ *
 * Field writers
 * ------------------------------------------------------------------ */

static void xc_wr(uint8_t *rec, uint16_t off, uint32_t v, uint8_t width) {
    uint8_t k;
    for (k = 0; k < width && k < 4; k++)
        rec[off + k] = (uint8_t)((v >> (8 * k)) & 0xFFu);
}

static void xc_fill(uint8_t *rec, uint16_t off, uint8_t v, uint8_t width) {
    uint8_t k;
    for (k = 0; k < width; k++)
        rec[off + k] = v;
}

/* Absent-column defaults (exe missing-column path, armor.bin-verified):
 * scalar bytes stay zero; linker-backed fields fill with 0xFF; type 22
 * stays 0x0000; bit fields stay clear. */
static void xc_write_absent(uint8_t *rec, const d2r_xc_col *c) {
    switch (c->type) {
    case 13: case 15: case 17: case 19: case 20: case 21: case 25:
        xc_fill(rec, c->off, 0xFF, c->width);
        break;
    case 22:
        xc_fill(rec, c->off, 0x00, c->width);
        break;
    case 23:
        /* No absent type-23 column exists in the 36 recovered tables;
         * leave the zero-fill (documented behavior). */
        break;
    default:
        break; /* scalars, strings, inline codes, bits: stay zero */
    }
}

static void xc_write_col(uint8_t *rec, uint16_t stride, const d2r_xc_col *c,
                         const char *cell, const d2r_xc_env *env) {
    int32_t v;
    uint32_t u;
    size_t n, k;
    const char *key;

    switch (c->type) {
    case 1: { /* inline string, NUL-padded, width includes the NUL */
        n = cell != NULL ? xc_strlen(cell) : 0;
        if (n > (size_t)(c->width > 0 ? c->width - 1 : 0))
            n = (size_t)(c->width > 0 ? c->width - 1 : 0);
        for (k = 0; k < n; k++)
            rec[c->off + k] = (uint8_t)cell[k];
        xc_fill(rec, (uint16_t)(c->off + n), 0x00,
                (uint8_t)(c->width - n));
        break;
    }
    case 2: case 8:
        xc_wr(rec, c->off, (uint32_t)xc_fold(cell), 4);
        break;
    case 3:
        xc_wr(rec, c->off, (uint32_t)xc_fold(cell) & 0xFFFFu, 2);
        break;
    case 4: case 6:
        rec[c->off] = (uint8_t)(xc_fold(cell) & 0xFF);
        break;
    case 9: case 10: { /* inline code, space-padded; empty cell = spaces */
        char buf[4] = {' ', ' ', ' ', ' '};
        n = cell != NULL ? xc_strlen(cell) : 0;
        if (n > 4) n = 4;
        for (k = 0; k < n; k++)
            buf[k] = cell[k];
        for (k = 0; k < 4; k++)
            rec[c->off + k] = (uint8_t)buf[k];
        if (c->type == 10 && cell != NULL && cell[0] != '\0')
            (void)xc_reg_key(env, c->link, cell);
        break;
    }
    case 13: case 15: case 19: case 20: case 21: {
        key = (cell != NULL) ? cell : "";
        u = xc_lookup_key(env, c->link, key);
        xc_wr(rec, c->off, u, c->width);
        break;
    }
    case 17:
        key = (cell != NULL) ? cell : "";
        u = xc_reg_key(env, c->link, key);
        xc_wr(rec, c->off, u, 2);
        break;
    case 22:
        if (cell == NULL || cell[0] == '\0')
            u = 5382u; /* engine's static empty-string entry (verified) */
        else
            u = xc_lookup_key(env, D2R_XC_LINK_STRPOOL, cell);
        xc_wr(rec, c->off, u, 2);
        break;
    case 23:
        /* Custom writer: the callback addresses the whole record (the
         * recovered writers emit multi-span results, e.g. monstats2's
         * 0x15+k count plus 12 codes at 0x26+12k). */
        if (env != NULL && env->callback != NULL)
            (void)env->callback(env->ud, c->link, c->sel, cell, rec, stride);
        break;
    case 25:
        /* Formula/param columns: the value is resolved through the env
         * keyed by the column's callback VA (the recovered writers differ:
         * 0x611BD0/0x611C70 leave empty cells 0xFFFFFFFF, the param
         * writers 0x6336A0/0x631530 leave them 0). Absent columns are
         * FF-filled before this point. */
        key = (cell != NULL) ? cell : "";
        u = xc_lookup_key(env, c->link, key);
        xc_wr(rec, c->off, u, 4);
        break;
    case 26:
        v = xc_fold(cell);
        {
            /* the registry's offset is the FINAL destination byte
             * (exe: byte = offset slot + aux/8, folded at transcription);
             * bit = aux % 8 (helpers 0x00410B10 set / 0x00410B50 clear —
             * set iff the fold is nonzero, clear otherwise). */
            uint16_t byte = c->off;
            uint8_t bit = (uint8_t)(c->aux % 8u);
            if (byte < stride) {
                if (v != 0) rec[byte] |= (uint8_t)(1u << bit);
                else rec[byte] &= (uint8_t)~(1u << bit);
            }
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ *
 * Compile
 * ------------------------------------------------------------------ */

int d2r_xc_compile(const d2r_xc_table *t, const d2r_xc_env *env,
                   uint8_t *out, size_t cap, size_t *out_len) {
    int rc;
    uint32_t count, ri, wo;
    const d2r_xc_col *c;
    uint16_t ncols = 0, stride;
    int32_t binds[512]; /* descriptors per table are <= 238; 2 KiB stack */

    if (out_len != NULL) *out_len = 0;
    if (t == NULL || t->schema == NULL || out == NULL || out_len == NULL)
        return D2R_XC_ERR_ARG;

    rc = xc_validate(t->schema);
    if (rc != D2R_XC_OK) return rc;
    if (t->nrows > 0 && t->rows == NULL) return D2R_XC_ERR_ARG;

    for (c = t->schema->cols; c->type != 0; c++) {
        if (ncols >= 512) return D2R_XC_ERR_SCHEMA;
        binds[ncols++] = (t->headers != NULL) ? xc_bind_header(t, c->name)
                                              : -1;
    }

    stride = t->schema->stride;
    count = d2r_xc_record_count(t);
    if ((size_t)4 + (size_t)count * stride > cap)
        return D2R_XC_ERR_TRUNCATED;

    out[0] = (uint8_t)(count & 0xFF);
    out[1] = (uint8_t)((count >> 8) & 0xFF);
    out[2] = (uint8_t)((count >> 16) & 0xFF);
    out[3] = (uint8_t)((count >> 24) & 0xFF);

    wo = 4;
    for (ri = 0; ri < t->nrows; ri++) {
        const d2r_xc_row *row = &t->rows[ri];
        uint8_t *rec = out + wo;
        uint16_t k;

        /* The LoD marker row: first cell exactly "Expansion". */
        if (row->cells != NULL && row->ncells >= 1 &&
            row->cells[0] != NULL &&
            strcmp(row->cells[0], "Expansion") == 0)
            continue;

        memset(rec, 0, stride);
        for (k = 0; k < ncols; k++) {
            c = &t->schema->cols[k];
            if (binds[k] < 0) {
                xc_write_absent(rec, c);
                continue;
            }
            {
                const char *cell = NULL;
                int32_t ci = binds[k];
                if (row->cells != NULL && (uint16_t)ci < row->ncells)
                    cell = row->cells[ci];
                xc_write_col(rec, stride, c, cell, env);
            }
        }
        wo += stride;
    }

    *out_len = (size_t)4 + (size_t)count * stride;
    return D2R_XC_OK;
}

/* ------------------------------------------------------------------ *
 * Registry
 * ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ *
 * Schema registry — transcription of the recovered 1.14d D2Common
 * column descriptors (docs/fleet/D2COMMON_SCHEMA.md, outbox appendix;
 * 1,242 nonterminal descriptors transcribed here; the exe instantiates
 * 1,628 because the shared 193-column items schema appears three times
 * — weapons/armor/misc alias one array below).
 *
 * Per descriptor: header name, exe type id, +0x8 auxiliary operand,
 * destination offset/width, +0x10 linker/callback VA, callback selector
 * (exe +0xC operand for type 23). Descriptor order is the exe's.
 * ------------------------------------------------------------------ */

#define XC_C(name, typ, aux, off, wid, lnk, sel) \
    { name, (uint8_t)(typ), (uint8_t)(aux), (uint16_t)(off), \
      (uint8_t)(wid), (uint32_t)(lnk), (uint8_t)(sel) }


static const d2r_xc_col k_cols_armor[] = {
    XC_C("code", 10, 0, 0x80, 4, 0x0096bcc4, 0),
    XC_C("namestr", 22, 0, 0xf4, 2, 0x006117b0, 0),
    XC_C("version", 3, 0, 0xf6, 2, 0x00000000, 0),
    XC_C("compactsave", 6, 0, 0x143, 1, 0x00000000, 0),
    XC_C("type", 15, 0, 0x11e, 2, 0x0096c824, 0),
    XC_C("type2", 15, 0, 0x120, 2, 0x0096c824, 0),
    XC_C("hit class", 13, 0, 0x13c, 1, 0x0096bc54, 0),
    XC_C("gemapplytype", 4, 0, 0x13e, 1, 0x00000000, 0),
    XC_C("levelreq", 4, 0, 0x13f, 1, 0x00000000, 0),
    XC_C("magic lvl", 4, 0, 0x140, 1, 0x00000000, 0),
    XC_C("auto prefix", 3, 0, 0xf8, 2, 0x00000000, 0),
    XC_C("gamble cost", 2, 0, 0xd4, 4, 0x00000000, 0),
    XC_C("alternategfx", 9, 0, 0x90, 4, 0x00000000, 0),
    XC_C("spawnable", 4, 0, 0x133, 1, 0x00000000, 0),
    XC_C("rarity", 4, 0, 0xfc, 1, 0x00000000, 0),
    XC_C("level", 4, 0, 0xfd, 1, 0x00000000, 0),
    XC_C("mindam", 6, 0, 0xfe, 1, 0x00000000, 0),
    XC_C("maxdam", 6, 0, 0xff, 1, 0x00000000, 0),
    XC_C("2handmindam", 6, 0, 0x102, 1, 0x00000000, 0),
    XC_C("2handmaxdam", 6, 0, 0x103, 1, 0x00000000, 0),
    XC_C("minmisdam", 4, 0, 0x100, 1, 0x00000000, 0),
    XC_C("maxmisdam", 4, 0, 0x101, 1, 0x00000000, 0),
    XC_C("minac", 2, 0, 0xcc, 4, 0x00000000, 0),
    XC_C("maxac", 2, 0, 0xd0, 4, 0x00000000, 0),
    XC_C("block", 6, 0, 0x111, 1, 0x00000000, 0),
    XC_C("absorbs", 6, 0, 0x10e, 1, 0x00000000, 0),
    XC_C("rangeadder", 6, 0, 0x104, 1, 0x00000000, 0),
    XC_C("speed", 2, 0, 0xd8, 4, 0x00000000, 0),
    XC_C("strbonus", 3, 0, 0x106, 2, 0x00000000, 0),
    XC_C("dexbonus", 3, 0, 0x108, 2, 0x00000000, 0),
    XC_C("reqstr", 3, 0, 0x10a, 2, 0x00000000, 0),
    XC_C("reqdex", 3, 0, 0x10c, 2, 0x00000000, 0),
    XC_C("invwidth", 4, 0, 0x10f, 1, 0x00000000, 0),
    XC_C("invheight", 4, 0, 0x110, 1, 0x00000000, 0),
    XC_C("stackable", 4, 0, 0x132, 1, 0x00000000, 0),
    XC_C("minstack", 2, 0, 0xe4, 4, 0x00000000, 0),
    XC_C("maxstack", 2, 0, 0xe8, 4, 0x00000000, 0),
    XC_C("spawnstack", 2, 0, 0xec, 4, 0x00000000, 0),
    XC_C("flippyfile", 1, 31, 0x0, 32, 0x00000000, 0),
    XC_C("invfile", 1, 31, 0x20, 32, 0x00000000, 0),
    XC_C("uniqueinvfile", 1, 31, 0x40, 32, 0x00000000, 0),
    XC_C("setinvfile", 1, 31, 0x60, 32, 0x00000000, 0),
    XC_C("durability", 6, 0, 0x112, 1, 0x00000000, 0),
    XC_C("nodurability", 4, 0, 0x113, 1, 0x00000000, 0),
    XC_C("missile", 6, 0, 0x114, 1, 0x00000000, 0),
    XC_C("component", 4, 0, 0x115, 1, 0x00000000, 0),
    XC_C("cost", 2, 0, 0xe0, 4, 0x00000000, 0),
    XC_C("normcode", 9, 0, 0x84, 4, 0x00000000, 0),
    XC_C("ubercode", 9, 0, 0x88, 4, 0x00000000, 0),
    XC_C("ultracode", 9, 0, 0x8c, 4, 0x00000000, 0),
    XC_C("wclass", 9, 0, 0xc0, 4, 0x00000000, 0),
    XC_C("2handedwclass", 9, 0, 0xc4, 4, 0x00000000, 0),
    XC_C("1or2handed", 6, 0, 0x13d, 1, 0x00000000, 0),
    XC_C("BetterGem", 9, 0, 0xbc, 4, 0x00000000, 0),
    XC_C("rArm", 6, 0, 0x116, 1, 0x00000000, 0),
    XC_C("lArm", 6, 0, 0x117, 1, 0x00000000, 0),
    XC_C("torso", 6, 0, 0x118, 1, 0x00000000, 0),
    XC_C("legs", 6, 0, 0x119, 1, 0x00000000, 0),
    XC_C("rspad", 6, 0, 0x11a, 1, 0x00000000, 0),
    XC_C("lspad", 6, 0, 0x11b, 1, 0x00000000, 0),
    XC_C("2handed", 6, 0, 0x11c, 1, 0x00000000, 0),
    XC_C("useable", 4, 0, 0x11d, 1, 0x00000000, 0),
    XC_C("subtype", 6, 0, 0x122, 1, 0x00000000, 0),
    XC_C("dropsound", 20, 0, 0x124, 2, 0x0096bdc8, 0),
    XC_C("dropsfxframe", 4, 0, 0x128, 1, 0x00000000, 0),
    XC_C("usesound", 20, 0, 0x126, 2, 0x0096bdc8, 0),
    XC_C("unique", 4, 0, 0x129, 1, 0x00000000, 0),
    XC_C("quest", 4, 0, 0x12a, 1, 0x00000000, 0),
    XC_C("questdiffcheck", 4, 0, 0x12b, 1, 0x00000000, 0),
    XC_C("transparent", 4, 0, 0x12c, 1, 0x00000000, 0),
    XC_C("transtbl", 4, 0, 0x12d, 1, 0x00000000, 0),
    XC_C("lightradius", 4, 0, 0x12f, 1, 0x00000000, 0),
    XC_C("belt", 4, 0, 0x130, 1, 0x00000000, 0),
    XC_C("autobelt", 4, 0, 0x131, 1, 0x00000000, 0),
    XC_C("missiletype", 3, 0, 0xfa, 2, 0x00000000, 0),
    XC_C("spellicon", 6, 0, 0x134, 1, 0x00000000, 0),
    XC_C("durwarning", 4, 0, 0x135, 1, 0x00000000, 0),
    XC_C("qntwarning", 4, 0, 0x136, 1, 0x00000000, 0),
    XC_C("hasinv", 6, 0, 0x137, 1, 0x00000000, 0),
    XC_C("gemsockets", 6, 0, 0x138, 1, 0x00000000, 0),
    XC_C("gemoffset", 2, 0, 0xf0, 4, 0x00000000, 0),
    XC_C("pSpell", 2, 0, 0x94, 4, 0x00000000, 0),
    XC_C("state", 20, 0, 0x98, 2, 0x0096bcf0, 0),
    XC_C("cstate1", 20, 0, 0x9a, 2, 0x0096bcf0, 0),
    XC_C("cstate2", 20, 0, 0x9c, 2, 0x0096bcf0, 0),
    XC_C("len", 25, 0, 0xb0, 4, 0x00631530, 0),
    XC_C("stat1", 20, 0, 0x9e, 2, 0x0096c800, 0),
    XC_C("calc1", 25, 0, 0xa4, 4, 0x00631530, 0),
    XC_C("stat2", 20, 0, 0xa0, 2, 0x0096c800, 0),
    XC_C("calc2", 25, 0, 0xa8, 4, 0x00631530, 0),
    XC_C("stat3", 20, 0, 0xa2, 2, 0x0096c800, 0),
    XC_C("calc3", 25, 0, 0xac, 4, 0x00631530, 0),
    XC_C("spelldesc", 4, 0, 0xb4, 1, 0x00000000, 0),
    XC_C("spelldescstr", 22, 0, 0xb6, 2, 0x006117b0, 0),
    XC_C("spelldesccalc", 25, 0, 0xb8, 4, 0x00631530, 0),
    XC_C("SkipName", 4, 0, 0x144, 1, 0x00000000, 0),
    XC_C("bitfield1", 2, 0, 0xdc, 4, 0x00000000, 0),
    XC_C("CharsiMin", 4, 0, 0x148, 1, 0x00000000, 0),
    XC_C("CharsiMax", 4, 0, 0x159, 1, 0x00000000, 0),
    XC_C("CharsiMagicMin", 4, 0, 0x16a, 1, 0x00000000, 0),
    XC_C("CharsiMagicMax", 4, 0, 0x17b, 1, 0x00000000, 0),
    XC_C("CharsiMagicLvl", 4, 0, 0x18c, 1, 0x00000000, 0),
    XC_C("GheedMin", 4, 0, 0x147, 1, 0x00000000, 0),
    XC_C("GheedMax", 4, 0, 0x158, 1, 0x00000000, 0),
    XC_C("GheedMagicMin", 4, 0, 0x169, 1, 0x00000000, 0),
    XC_C("GheedMagicMax", 4, 0, 0x17a, 1, 0x00000000, 0),
    XC_C("GheedMagicLvl", 4, 0, 0x18b, 1, 0x00000000, 0),
    XC_C("AkaraMin", 4, 0, 0x146, 1, 0x00000000, 0),
    XC_C("AkaraMax", 4, 0, 0x157, 1, 0x00000000, 0),
    XC_C("AkaraMagicMin", 4, 0, 0x168, 1, 0x00000000, 0),
    XC_C("AkaraMagicMax", 4, 0, 0x179, 1, 0x00000000, 0),
    XC_C("AkaraMagicLvl", 4, 0, 0x18a, 1, 0x00000000, 0),
    XC_C("FaraMin", 4, 0, 0x149, 1, 0x00000000, 0),
    XC_C("FaraMax", 4, 0, 0x15a, 1, 0x00000000, 0),
    XC_C("FaraMagicMin", 4, 0, 0x16b, 1, 0x00000000, 0),
    XC_C("FaraMagicMax", 4, 0, 0x17c, 1, 0x00000000, 0),
    XC_C("FaraMagicLvl", 4, 0, 0x18d, 1, 0x00000000, 0),
    XC_C("LysanderMin", 4, 0, 0x14a, 1, 0x00000000, 0),
    XC_C("LysanderMax", 4, 0, 0x15b, 1, 0x00000000, 0),
    XC_C("LysanderMagicMin", 4, 0, 0x16c, 1, 0x00000000, 0),
    XC_C("LysanderMagicMax", 4, 0, 0x17d, 1, 0x00000000, 0),
    XC_C("LysanderMagicLvl", 4, 0, 0x18e, 1, 0x00000000, 0),
    XC_C("DrognanMin", 4, 0, 0x14b, 1, 0x00000000, 0),
    XC_C("DrognanMax", 4, 0, 0x15c, 1, 0x00000000, 0),
    XC_C("DrognanMagicMin", 4, 0, 0x16d, 1, 0x00000000, 0),
    XC_C("DrognanMagicMax", 4, 0, 0x17e, 1, 0x00000000, 0),
    XC_C("DrognanMagicLvl", 4, 0, 0x18f, 1, 0x00000000, 0),
    XC_C("HraltiMin", 4, 0, 0x14c, 1, 0x00000000, 0),
    XC_C("HraltiMax", 4, 0, 0x15d, 1, 0x00000000, 0),
    XC_C("HraltiMagicMin", 4, 0, 0x16e, 1, 0x00000000, 0),
    XC_C("HraltiMagicMax", 4, 0, 0x17f, 1, 0x00000000, 0),
    XC_C("HraltiMagicLvl", 4, 0, 0x190, 1, 0x00000000, 0),
    XC_C("AlkorMin", 4, 0, 0x14d, 1, 0x00000000, 0),
    XC_C("AlkorMax", 4, 0, 0x15e, 1, 0x00000000, 0),
    XC_C("AlkorMagicMin", 4, 0, 0x16f, 1, 0x00000000, 0),
    XC_C("AlkorMagicMax", 4, 0, 0x180, 1, 0x00000000, 0),
    XC_C("AlkorMagicLvl", 4, 0, 0x191, 1, 0x00000000, 0),
    XC_C("OrmusMin", 4, 0, 0x14e, 1, 0x00000000, 0),
    XC_C("OrmusMax", 4, 0, 0x15f, 1, 0x00000000, 0),
    XC_C("OrmusMagicMin", 4, 0, 0x170, 1, 0x00000000, 0),
    XC_C("OrmusMagicMax", 4, 0, 0x181, 1, 0x00000000, 0),
    XC_C("OrmusMagicLvl", 4, 0, 0x192, 1, 0x00000000, 0),
    XC_C("ElzixMin", 4, 0, 0x14f, 1, 0x00000000, 0),
    XC_C("ElzixMax", 4, 0, 0x160, 1, 0x00000000, 0),
    XC_C("ElzixMagicMin", 4, 0, 0x171, 1, 0x00000000, 0),
    XC_C("ElzixMagicMax", 4, 0, 0x182, 1, 0x00000000, 0),
    XC_C("ElzixMagicLvl", 4, 0, 0x193, 1, 0x00000000, 0),
    XC_C("AshearaMin", 4, 0, 0x150, 1, 0x00000000, 0),
    XC_C("AshearaMax", 4, 0, 0x161, 1, 0x00000000, 0),
    XC_C("AshearaMagicMin", 4, 0, 0x172, 1, 0x00000000, 0),
    XC_C("AshearaMagicMax", 4, 0, 0x183, 1, 0x00000000, 0),
    XC_C("AshearaMagicLvl", 4, 0, 0x194, 1, 0x00000000, 0),
    XC_C("CainMin", 4, 0, 0x151, 1, 0x00000000, 0),
    XC_C("CainMax", 4, 0, 0x162, 1, 0x00000000, 0),
    XC_C("CainMagicMin", 4, 0, 0x173, 1, 0x00000000, 0),
    XC_C("CainMagicMax", 4, 0, 0x184, 1, 0x00000000, 0),
    XC_C("CainMagicLvl", 4, 0, 0x195, 1, 0x00000000, 0),
    XC_C("HalbuMin", 4, 0, 0x152, 1, 0x00000000, 0),
    XC_C("HalbuMax", 4, 0, 0x163, 1, 0x00000000, 0),
    XC_C("HalbuMagicMin", 4, 0, 0x174, 1, 0x00000000, 0),
    XC_C("HalbuMagicMax", 4, 0, 0x185, 1, 0x00000000, 0),
    XC_C("HalbuMagicLvl", 4, 0, 0x196, 1, 0x00000000, 0),
    XC_C("JamellaMin", 4, 0, 0x153, 1, 0x00000000, 0),
    XC_C("JamellaMax", 4, 0, 0x164, 1, 0x00000000, 0),
    XC_C("JamellaMagicMin", 4, 0, 0x175, 1, 0x00000000, 0),
    XC_C("JamellaMagicMax", 4, 0, 0x186, 1, 0x00000000, 0),
    XC_C("JamellaMagicLvl", 4, 0, 0x197, 1, 0x00000000, 0),
    XC_C("MalahMin", 4, 0, 0x154, 1, 0x00000000, 0),
    XC_C("MalahMax", 4, 0, 0x165, 1, 0x00000000, 0),
    XC_C("MalahMagicMin", 4, 0, 0x176, 1, 0x00000000, 0),
    XC_C("MalahMagicMax", 4, 0, 0x187, 1, 0x00000000, 0),
    XC_C("MalahMagicLvl", 4, 0, 0x198, 1, 0x00000000, 0),
    XC_C("LarzukMin", 4, 0, 0x155, 1, 0x00000000, 0),
    XC_C("LarzukMax", 4, 0, 0x166, 1, 0x00000000, 0),
    XC_C("LarzukMagicMin", 4, 0, 0x177, 1, 0x00000000, 0),
    XC_C("LarzukMagicMax", 4, 0, 0x188, 1, 0x00000000, 0),
    XC_C("LarzukMagicLvl", 4, 0, 0x199, 1, 0x00000000, 0),
    XC_C("DrehyaMin", 4, 0, 0x156, 1, 0x00000000, 0),
    XC_C("DrehyaMax", 4, 0, 0x167, 1, 0x00000000, 0),
    XC_C("DrehyaMagicMin", 4, 0, 0x178, 1, 0x00000000, 0),
    XC_C("DrehyaMagicMax", 4, 0, 0x189, 1, 0x00000000, 0),
    XC_C("DrehyaMagicLvl", 4, 0, 0x19a, 1, 0x00000000, 0),
    XC_C("Transmogrify", 6, 0, 0x139, 1, 0x00000000, 0),
    XC_C("TMogType", 9, 0, 0xc8, 4, 0x00000000, 0),
    XC_C("TMogMin", 6, 0, 0x13a, 1, 0x00000000, 0),
    XC_C("TMogMax", 6, 0, 0x13b, 1, 0x00000000, 0),
    XC_C("Transform", 4, 0, 0x141, 1, 0x00000000, 0),
    XC_C("InvTrans", 4, 0, 0x142, 1, 0x00000000, 0),
    XC_C("PermStoreItem", 4, 0, 0x1a4, 1, 0x00000000, 0),
    XC_C("multibuy", 4, 0, 0x1a5, 1, 0x00000000, 0),
    XC_C("NightmareUpgrade", 9, 0, 0x19c, 4, 0x00000000, 0),
    XC_C("HellUpgrade", 9, 0, 0x1a0, 4, 0x00000000, 0),
    XC_C("Nameable", 4, 0, 0x145, 1, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_books[] = {
    XC_C("name", 22, 0, 0x0, 2, 0x006117b0, 0),
    XC_C("scrollspellcode", 9, 0, 0x18, 4, 0x00000000, 0),
    XC_C("bookspellcode", 9, 0, 0x1c, 4, 0x00000000, 0),
    XC_C("pSpell", 2, 0, 0x4, 4, 0x00000000, 0),
    XC_C("scrollskill", 19, 0, 0x8, 4, 0x0096c7cc, 0),
    XC_C("bookskill", 19, 0, 0xc, 4, 0x0096c7cc, 0),
    XC_C("spellicon", 4, 0, 0x2, 1, 0x00000000, 0),
    XC_C("basecost", 2, 0, 0x10, 4, 0x00000000, 0),
    XC_C("costpercharge", 2, 0, 0x14, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_compcode[] = {
    XC_C("code", 10, 0, 0x0, 4, 0x0096bcb0, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_cubemain[] = {
    XC_C("enabled", 4, 0, 0x0, 1, 0x00000000, 0),
    XC_C("ladder", 4, 0, 0x1, 1, 0x00000000, 0),
    XC_C("min diff", 4, 0, 0x2, 1, 0x00000000, 0),
    XC_C("op", 4, 0, 0x4, 1, 0x00000000, 0),
    XC_C("param", 2, 0, 0x8, 4, 0x006690e0, 0),
    XC_C("value", 2, 0, 0xc, 4, 0x00000000, 0),
    XC_C("class", 13, 0, 0x3, 1, 0x0096bc34, 0),
    XC_C("numinputs", 4, 0, 0x10, 1, 0x00000000, 0),
    XC_C("version", 3, 0, 0x12, 2, 0x00000000, 0),
    XC_C("input 1", 23, 0, 0x14, 8, 0x00669080, 0),
    XC_C("input 2", 23, 0, 0x1c, 8, 0x00669080, 1),
    XC_C("input 3", 23, 0, 0x24, 8, 0x00669080, 2),
    XC_C("input 4", 23, 0, 0x2c, 8, 0x00669080, 3),
    XC_C("input 5", 23, 0, 0x34, 8, 0x00669080, 4),
    XC_C("input 6", 23, 0, 0x3c, 8, 0x00669080, 5),
    XC_C("input 7", 23, 0, 0x44, 8, 0x00669080, 6),
    XC_C("output", 23, 0, 0x4c, 84, 0x006690b0, 0),
    XC_C("lvl", 4, 0, 0x55, 1, 0x00000000, 0),
    XC_C("plvl", 4, 0, 0x56, 1, 0x00000000, 0),
    XC_C("ilvl", 4, 0, 0x57, 1, 0x00000000, 0),
    XC_C("mod 1", 19, 0, 0x64, 4, 0x0096bcd8, 0),
    XC_C("mod 1 chance", 4, 0, 0x6e, 1, 0x00000000, 0),
    XC_C("mod 1 param", 3, 0, 0x68, 2, 0x00000000, 0),
    XC_C("mod 1 min", 3, 0, 0x6a, 2, 0x00000000, 0),
    XC_C("mod 1 max", 3, 0, 0x6c, 2, 0x00000000, 0),
    XC_C("mod 2", 19, 0, 0x70, 4, 0x0096bcd8, 0),
    XC_C("mod 2 chance", 4, 0, 0x7a, 1, 0x00000000, 0),
    XC_C("mod 2 param", 3, 0, 0x74, 2, 0x00000000, 0),
    XC_C("mod 2 min", 3, 0, 0x76, 2, 0x00000000, 0),
    XC_C("mod 2 max", 3, 0, 0x78, 2, 0x00000000, 0),
    XC_C("mod 3", 19, 0, 0x7c, 4, 0x0096bcd8, 0),
    XC_C("mod 3 chance", 4, 0, 0x86, 1, 0x00000000, 0),
    XC_C("mod 3 param", 3, 0, 0x80, 2, 0x00000000, 0),
    XC_C("mod 3 min", 3, 0, 0x82, 2, 0x00000000, 0),
    XC_C("mod 3 max", 3, 0, 0x84, 2, 0x00000000, 0),
    XC_C("mod 4", 19, 0, 0x88, 4, 0x0096bcd8, 0),
    XC_C("mod 4 chance", 4, 0, 0x92, 1, 0x00000000, 0),
    XC_C("mod 4 param", 3, 0, 0x8c, 2, 0x00000000, 0),
    XC_C("mod 4 min", 3, 0, 0x8e, 2, 0x00000000, 0),
    XC_C("mod 4 max", 3, 0, 0x90, 2, 0x00000000, 0),
    XC_C("mod 5", 19, 0, 0x94, 4, 0x0096bcd8, 0),
    XC_C("mod 5 chance", 4, 0, 0x9e, 1, 0x00000000, 0),
    XC_C("mod 5 param", 3, 0, 0x98, 2, 0x00000000, 0),
    XC_C("mod 5 min", 3, 0, 0x9a, 2, 0x00000000, 0),
    XC_C("mod 5 max", 3, 0, 0x9c, 2, 0x00000000, 0),
    XC_C("output b", 23, 0, 0xa0, 84, 0x006690b0, 1),
    XC_C("b lvl", 4, 0, 0xa9, 1, 0x00000000, 0),
    XC_C("b plvl", 4, 0, 0xaa, 1, 0x00000000, 0),
    XC_C("b ilvl", 4, 0, 0xab, 1, 0x00000000, 0),
    XC_C("b mod 1", 19, 0, 0xb8, 4, 0x0096bcd8, 0),
    XC_C("b mod 1 chance", 4, 0, 0xc2, 1, 0x00000000, 0),
    XC_C("b mod 1 param", 3, 0, 0xbc, 2, 0x00000000, 0),
    XC_C("b mod 1 min", 3, 0, 0xbe, 2, 0x00000000, 0),
    XC_C("b mod 1 max", 3, 0, 0xc0, 2, 0x00000000, 0),
    XC_C("b mod 2", 19, 0, 0xc4, 4, 0x0096bcd8, 0),
    XC_C("b mod 2 chance", 4, 0, 0xce, 1, 0x00000000, 0),
    XC_C("b mod 2 param", 3, 0, 0xc8, 2, 0x00000000, 0),
    XC_C("b mod 2 min", 3, 0, 0xca, 2, 0x00000000, 0),
    XC_C("b mod 2 max", 3, 0, 0xcc, 2, 0x00000000, 0),
    XC_C("b mod 3", 19, 0, 0xd0, 4, 0x0096bcd8, 0),
    XC_C("b mod 3 chance", 4, 0, 0xda, 1, 0x00000000, 0),
    XC_C("b mod 3 param", 3, 0, 0xd4, 2, 0x00000000, 0),
    XC_C("b mod 3 min", 3, 0, 0xd6, 2, 0x00000000, 0),
    XC_C("b mod 3 max", 3, 0, 0xd8, 2, 0x00000000, 0),
    XC_C("b mod 4", 19, 0, 0xdc, 4, 0x0096bcd8, 0),
    XC_C("b mod 4 chance", 4, 0, 0xe6, 1, 0x00000000, 0),
    XC_C("b mod 4 param", 3, 0, 0xe0, 2, 0x00000000, 0),
    XC_C("b mod 4 min", 3, 0, 0xe2, 2, 0x00000000, 0),
    XC_C("b mod 4 max", 3, 0, 0xe4, 2, 0x00000000, 0),
    XC_C("b mod 5", 19, 0, 0xe8, 4, 0x0096bcd8, 0),
    XC_C("b mod 5 chance", 4, 0, 0xf2, 1, 0x00000000, 0),
    XC_C("b mod 5 param", 3, 0, 0xec, 2, 0x00000000, 0),
    XC_C("b mod 5 min", 3, 0, 0xee, 2, 0x00000000, 0),
    XC_C("b mod 5 max", 3, 0, 0xf0, 2, 0x00000000, 0),
    XC_C("output c", 23, 0, 0xf4, 84, 0x006690b0, 2),
    XC_C("c lvl", 4, 0, 0xfd, 1, 0x00000000, 0),
    XC_C("c plvl", 4, 0, 0xfe, 1, 0x00000000, 0),
    XC_C("c ilvl", 4, 0, 0xff, 1, 0x00000000, 0),
    XC_C("c mod 1", 19, 0, 0x10c, 4, 0x0096bcd8, 0),
    XC_C("c mod 1 chance", 4, 0, 0x116, 1, 0x00000000, 0),
    XC_C("c mod 1 param", 3, 0, 0x110, 2, 0x00000000, 0),
    XC_C("c mod 1 min", 3, 0, 0x112, 2, 0x00000000, 0),
    XC_C("c mod 1 max", 3, 0, 0x114, 2, 0x00000000, 0),
    XC_C("c mod 2", 19, 0, 0x118, 4, 0x0096bcd8, 0),
    XC_C("c mod 2 chance", 4, 0, 0x122, 1, 0x00000000, 0),
    XC_C("c mod 2 param", 3, 0, 0x11c, 2, 0x00000000, 0),
    XC_C("c mod 2 min", 3, 0, 0x11e, 2, 0x00000000, 0),
    XC_C("c mod 2 max", 3, 0, 0x120, 2, 0x00000000, 0),
    XC_C("c mod 3", 19, 0, 0x124, 4, 0x0096bcd8, 0),
    XC_C("c mod 3 chance", 4, 0, 0x12e, 1, 0x00000000, 0),
    XC_C("c mod 3 param", 3, 0, 0x128, 2, 0x00000000, 0),
    XC_C("c mod 3 min", 3, 0, 0x12a, 2, 0x00000000, 0),
    XC_C("c mod 3 max", 3, 0, 0x12c, 2, 0x00000000, 0),
    XC_C("c mod 4", 19, 0, 0x130, 4, 0x0096bcd8, 0),
    XC_C("c mod 4 chance", 4, 0, 0x13a, 1, 0x00000000, 0),
    XC_C("c mod 4 param", 3, 0, 0x134, 2, 0x00000000, 0),
    XC_C("c mod 4 min", 3, 0, 0x136, 2, 0x00000000, 0),
    XC_C("c mod 4 max", 3, 0, 0x138, 2, 0x00000000, 0),
    XC_C("c mod 5", 19, 0, 0x13c, 4, 0x0096bcd8, 0),
    XC_C("c mod 5 chance", 4, 0, 0x146, 1, 0x00000000, 0),
    XC_C("c mod 5 param", 3, 0, 0x140, 2, 0x00000000, 0),
    XC_C("c mod 5 min", 3, 0, 0x142, 2, 0x00000000, 0),
    XC_C("c mod 5 max", 3, 0, 0x144, 2, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_elemtypes[] = {
    XC_C("code", 10, 0, 0x0, 4, 0x0096bc4c, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_events[] = {
    XC_C("event", 17, 0, 0x0, 2, 0x0096bca8, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_experience[] = {
    XC_C("Amazon", 2, 0, 0x0, 4, 0x00000000, 0),
    XC_C("Sorceress", 2, 0, 0x4, 4, 0x00000000, 0),
    XC_C("Necromancer", 2, 0, 0x8, 4, 0x00000000, 0),
    XC_C("Paladin", 2, 0, 0xc, 4, 0x00000000, 0),
    XC_C("Barbarian", 2, 0, 0x10, 4, 0x00000000, 0),
    XC_C("Druid", 2, 0, 0x14, 4, 0x00000000, 0),
    XC_C("Assassin", 2, 0, 0x18, 4, 0x00000000, 0),
    XC_C("ExpRatio", 2, 0, 0x1c, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_itemratio[] = {
    XC_C("Version", 3, 0, 0x40, 2, 0x00000000, 0),
    XC_C("Uber", 4, 0, 0x42, 1, 0x00000000, 0),
    XC_C("Class Specific", 4, 0, 0x43, 1, 0x00000000, 0),
    XC_C("Unique", 2, 0, 0x0, 4, 0x00000000, 0),
    XC_C("UniqueDivisor", 2, 0, 0x4, 4, 0x00000000, 0),
    XC_C("UniqueMin", 2, 0, 0x8, 4, 0x00000000, 0),
    XC_C("Rare", 2, 0, 0xc, 4, 0x00000000, 0),
    XC_C("RareDivisor", 2, 0, 0x10, 4, 0x00000000, 0),
    XC_C("RareMin", 2, 0, 0x14, 4, 0x00000000, 0),
    XC_C("Set", 2, 0, 0x18, 4, 0x00000000, 0),
    XC_C("SetDivisor", 2, 0, 0x1c, 4, 0x00000000, 0),
    XC_C("SetMin", 2, 0, 0x20, 4, 0x00000000, 0),
    XC_C("Magic", 2, 0, 0x24, 4, 0x00000000, 0),
    XC_C("MagicDivisor", 2, 0, 0x28, 4, 0x00000000, 0),
    XC_C("MagicMin", 2, 0, 0x2c, 4, 0x00000000, 0),
    XC_C("HiQuality", 2, 0, 0x30, 4, 0x00000000, 0),
    XC_C("HiQualityDivisor", 2, 0, 0x34, 4, 0x00000000, 0),
    XC_C("Normal", 2, 0, 0x38, 4, 0x00000000, 0),
    XC_C("NormalDivisor", 2, 0, 0x3c, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_lvlmaze[] = {
    XC_C("Level", 2, 0, 0x0, 4, 0x00000000, 0),
    XC_C("Rooms", 2, 0, 0x4, 4, 0x00000000, 0),
    XC_C("Rooms(N)", 2, 0, 0x8, 4, 0x00000000, 0),
    XC_C("Rooms(H)", 2, 0, 0xc, 4, 0x00000000, 0),
    XC_C("SizeX", 2, 0, 0x10, 4, 0x00000000, 0),
    XC_C("SizeY", 2, 0, 0x14, 4, 0x00000000, 0),
    XC_C("Merge", 2, 0, 0x18, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_magicsuffix[] = {
    XC_C("name", 1, 31, 0x0, 32, 0x00000000, 0),
    XC_C("spawnable", 4, 0, 0x54, 1, 0x00000000, 0),
    XC_C("level", 2, 0, 0x58, 4, 0x00000000, 0),
    XC_C("group", 2, 0, 0x5c, 4, 0x00000000, 0),
    XC_C("version", 3, 0, 0x22, 2, 0x00000000, 0),
    XC_C("divide", 2, 0, 0x84, 4, 0x00000000, 0),
    XC_C("multiply", 2, 0, 0x88, 4, 0x00000000, 0),
    XC_C("add", 2, 0, 0x8c, 4, 0x00000000, 0),
    XC_C("rare", 4, 0, 0x64, 1, 0x00000000, 0),
    XC_C("maxlevel", 2, 0, 0x60, 4, 0x00000000, 0),
    XC_C("levelreq", 4, 0, 0x65, 1, 0x00000000, 0),
    XC_C("classspecific", 13, 0, 0x66, 1, 0x0096bc34, 0),
    XC_C("class", 13, 0, 0x67, 1, 0x0096bc34, 0),
    XC_C("classlevelreq", 4, 0, 0x68, 1, 0x00000000, 0),
    XC_C("itype1", 15, 0, 0x6a, 2, 0x0096c824, 0),
    XC_C("itype2", 15, 0, 0x6c, 2, 0x0096c824, 0),
    XC_C("itype3", 15, 0, 0x6e, 2, 0x0096c824, 0),
    XC_C("itype4", 15, 0, 0x70, 2, 0x0096c824, 0),
    XC_C("itype5", 15, 0, 0x72, 2, 0x0096c824, 0),
    XC_C("itype6", 15, 0, 0x74, 2, 0x0096c824, 0),
    XC_C("itype7", 15, 0, 0x76, 2, 0x0096c824, 0),
    XC_C("etype1", 15, 0, 0x78, 2, 0x0096c824, 0),
    XC_C("etype2", 15, 0, 0x7a, 2, 0x0096c824, 0),
    XC_C("etype3", 15, 0, 0x7c, 2, 0x0096c824, 0),
    XC_C("etype4", 15, 0, 0x7e, 2, 0x0096c824, 0),
    XC_C("etype5", 15, 0, 0x80, 2, 0x0096c824, 0),
    XC_C("transformcolor", 13, 0, 0x56, 1, 0x0096c5e4, 0),
    XC_C("frequency", 4, 0, 0x82, 1, 0x00000000, 0),
    XC_C("mod1code", 19, 0, 0x24, 4, 0x0096bcd8, 0),
    XC_C("mod1param", 25, 0, 0x28, 4, 0x006336a0, 0),
    XC_C("mod1min", 2, 0, 0x2c, 4, 0x00000000, 0),
    XC_C("mod1max", 2, 0, 0x30, 4, 0x00000000, 0),
    XC_C("mod2code", 19, 0, 0x34, 4, 0x0096bcd8, 0),
    XC_C("mod2param", 25, 0, 0x38, 4, 0x006336a0, 0),
    XC_C("mod2min", 2, 0, 0x3c, 4, 0x00000000, 0),
    XC_C("mod2max", 2, 0, 0x40, 4, 0x00000000, 0),
    XC_C("mod3code", 19, 0, 0x44, 4, 0x0096bcd8, 0),
    XC_C("mod3param", 25, 0, 0x48, 4, 0x006336a0, 0),
    XC_C("mod3min", 2, 0, 0x4c, 4, 0x00000000, 0),
    XC_C("mod3max", 2, 0, 0x50, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_misscalc[] = {
    XC_C("code", 10, 0, 0x0, 4, 0x0096bc8c, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monai[] = {
    XC_C("AI", 17, 0, 0x0, 2, 0x0096bcbc, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monequip[] = {
    XC_C("monster", 20, 0, 0x0, 2, 0x0096c6ac, 0),
    XC_C("level", 3, 0, 0x2, 2, 0x00000000, 0),
    XC_C("oninit", 4, 0, 0x4, 1, 0x00000000, 0),
    XC_C("item1", 9, 0, 0x8, 4, 0x0096bcc4, 0),
    XC_C("loc1", 13, 0, 0x14, 1, 0x0096bc3c, 0),
    XC_C("mod1", 4, 0, 0x17, 1, 0x00000000, 0),
    XC_C("item2", 9, 0, 0xc, 4, 0x0096bcc4, 0),
    XC_C("loc2", 13, 0, 0x15, 1, 0x0096bc3c, 0),
    XC_C("mod2", 4, 0, 0x18, 1, 0x00000000, 0),
    XC_C("item3", 9, 0, 0x10, 4, 0x0096bcc4, 0),
    XC_C("loc3", 13, 0, 0x16, 1, 0x0096bc3c, 0),
    XC_C("mod3", 4, 0, 0x19, 1, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monlvl[] = {
    XC_C("AC", 2, 0, 0x0, 4, 0x00000000, 0),
    XC_C("AC(N)", 2, 0, 0x4, 4, 0x00000000, 0),
    XC_C("AC(H)", 2, 0, 0x8, 4, 0x00000000, 0),
    XC_C("TH", 2, 0, 0x18, 4, 0x00000000, 0),
    XC_C("TH(N)", 2, 0, 0x1c, 4, 0x00000000, 0),
    XC_C("TH(H)", 2, 0, 0x20, 4, 0x00000000, 0),
    XC_C("HP", 2, 0, 0x30, 4, 0x00000000, 0),
    XC_C("HP(N)", 2, 0, 0x34, 4, 0x00000000, 0),
    XC_C("HP(H)", 2, 0, 0x38, 4, 0x00000000, 0),
    XC_C("DM", 2, 0, 0x48, 4, 0x00000000, 0),
    XC_C("DM(N)", 2, 0, 0x4c, 4, 0x00000000, 0),
    XC_C("DM(H)", 2, 0, 0x50, 4, 0x00000000, 0),
    XC_C("XP", 2, 0, 0x60, 4, 0x00000000, 0),
    XC_C("XP(N)", 2, 0, 0x64, 4, 0x00000000, 0),
    XC_C("XP(H)", 2, 0, 0x68, 4, 0x00000000, 0),
    XC_C("L-AC", 2, 0, 0xc, 4, 0x00000000, 0),
    XC_C("L-AC(N)", 2, 0, 0x10, 4, 0x00000000, 0),
    XC_C("L-AC(H)", 2, 0, 0x14, 4, 0x00000000, 0),
    XC_C("L-TH", 2, 0, 0x24, 4, 0x00000000, 0),
    XC_C("L-TH(N)", 2, 0, 0x28, 4, 0x00000000, 0),
    XC_C("L-TH(H)", 2, 0, 0x2c, 4, 0x00000000, 0),
    XC_C("L-HP", 2, 0, 0x3c, 4, 0x00000000, 0),
    XC_C("L-HP(N)", 2, 0, 0x40, 4, 0x00000000, 0),
    XC_C("L-HP(H)", 2, 0, 0x44, 4, 0x00000000, 0),
    XC_C("L-DM", 2, 0, 0x54, 4, 0x00000000, 0),
    XC_C("L-DM(N)", 2, 0, 0x58, 4, 0x00000000, 0),
    XC_C("L-DM(H)", 2, 0, 0x5c, 4, 0x00000000, 0),
    XC_C("L-XP", 2, 0, 0x6c, 4, 0x00000000, 0),
    XC_C("L-XP(N)", 2, 0, 0x70, 4, 0x00000000, 0),
    XC_C("L-XP(H)", 2, 0, 0x74, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monmode[] = {
    XC_C("name", 1, 31, 0x0, 32, 0x00000000, 0),
    XC_C("token", 9, 0, 0x20, 4, 0x00000000, 0),
    XC_C("DT_Dir", 6, 0, 0x24, 1, 0x00000000, 0),
    XC_C("NU_Dir", 6, 0, 0x25, 1, 0x00000000, 0),
    XC_C("WL_Dir", 6, 0, 0x26, 1, 0x00000000, 0),
    XC_C("GH_Dir", 6, 0, 0x27, 1, 0x00000000, 0),
    XC_C("A1_Dir", 6, 0, 0x28, 1, 0x00000000, 0),
    XC_C("A2_Dir", 6, 0, 0x29, 1, 0x00000000, 0),
    XC_C("BL_Dir", 6, 0, 0x2a, 1, 0x00000000, 0),
    XC_C("SC_Dir", 6, 0, 0x2b, 1, 0x00000000, 0),
    XC_C("S1_Dir", 6, 0, 0x2c, 1, 0x00000000, 0),
    XC_C("S2_Dir", 6, 0, 0x2d, 1, 0x00000000, 0),
    XC_C("S3_Dir", 6, 0, 0x2e, 1, 0x00000000, 0),
    XC_C("S4_Dir", 6, 0, 0x2f, 1, 0x00000000, 0),
    XC_C("DD_Dir", 6, 0, 0x30, 1, 0x00000000, 0),
    XC_C("KB_Dir", 6, 0, 0x31, 1, 0x00000000, 0),
    XC_C("SQ_Dir", 6, 0, 0x32, 1, 0x00000000, 0),
    XC_C("RN_Dir", 6, 0, 0x33, 1, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monplace[] = {
    XC_C("code", 17, 0, 0x0, 2, 0x0096c6d0, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monpreset[] = {
    XC_C("Act", 4, 0, 0x0, 1, 0x00000000, 0),
    XC_C("Place", 23, 0, 0x1, 3, 0x00659990, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monseq[] = {
    XC_C("sequence", 17, 0, 0x0, 2, 0x0096c7ac, 0),
    XC_C("mode", 13, 0, 0x2, 1, 0x0096bc5c, 0),
    XC_C("frame", 4, 0, 0x3, 1, 0x00000000, 0),
    XC_C("dir", 4, 0, 0x4, 1, 0x00000000, 0),
    XC_C("event", 4, 0, 0x5, 1, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_monstats2[] = {
    XC_C("Id", 17, 0, 0x0, 2, 0x0096c6c4, 0),
    XC_C("Height", 4, 0, 0xb, 1, 0x00000000, 0),
    XC_C("overlayHeight", 4, 0, 0xc, 1, 0x00000000, 0),
    XC_C("pixHeight", 4, 0, 0xd, 1, 0x00000000, 0),
    XC_C("SizeX", 4, 0, 0x8, 1, 0x00000000, 0),
    XC_C("SizeY", 4, 0, 0x9, 1, 0x00000000, 0),
    XC_C("spawnCol", 4, 0, 0xa, 1, 0x00000000, 0),
    XC_C("MeleeRng", 4, 0, 0xe, 1, 0x00000000, 0),
    XC_C("BaseW", 9, 0, 0x10, 4, 0x00000000, 0),
    XC_C("HitClass", 4, 0, 0x14, 1, 0x00000000, 0),
    XC_C("HDv", 23, 0, 0x15, 1, 0x00657010, 0),
    XC_C("TRv", 23, 0, 0x16, 1, 0x00657010, 1),
    XC_C("LGv", 23, 0, 0x17, 1, 0x00657010, 2),
    XC_C("Rav", 23, 0, 0x18, 1, 0x00657010, 3),
    XC_C("Lav", 23, 0, 0x19, 1, 0x00657010, 4),
    XC_C("RHv", 23, 0, 0x1a, 1, 0x00657010, 5),
    XC_C("LHv", 23, 0, 0x1b, 1, 0x00657010, 6),
    XC_C("SHv", 23, 0, 0x1c, 1, 0x00657010, 7),
    XC_C("S1v", 23, 0, 0x1d, 1, 0x00657010, 8),
    XC_C("S2v", 23, 0, 0x1e, 1, 0x00657010, 9),
    XC_C("S3v", 23, 0, 0x1f, 1, 0x00657010, 10),
    XC_C("S4v", 23, 0, 0x20, 1, 0x00657010, 11),
    XC_C("S5v", 23, 0, 0x21, 1, 0x00657010, 12),
    XC_C("S6v", 23, 0, 0x22, 1, 0x00657010, 13),
    XC_C("S7v", 23, 0, 0x23, 1, 0x00657010, 14),
    XC_C("S8v", 23, 0, 0x24, 1, 0x00657010, 15),
    XC_C("HD", 26, 0, 0xe8, 1, 0x00000000, 0),
    XC_C("TR", 26, 1, 0xe8, 1, 0x00000000, 0),
    XC_C("LG", 26, 2, 0xe8, 1, 0x00000000, 0),
    XC_C("RA", 26, 3, 0xe8, 1, 0x00000000, 0),
    XC_C("LA", 26, 4, 0xe8, 1, 0x00000000, 0),
    XC_C("RH", 26, 5, 0xe8, 1, 0x00000000, 0),
    XC_C("LH", 26, 6, 0xe8, 1, 0x00000000, 0),
    XC_C("SH", 26, 7, 0xe8, 1, 0x00000000, 0),
    XC_C("S1", 26, 8, 0xe9, 1, 0x00000000, 0),
    XC_C("S2", 26, 9, 0xe9, 1, 0x00000000, 0),
    XC_C("S3", 26, 10, 0xe9, 1, 0x00000000, 0),
    XC_C("S4", 26, 11, 0xe9, 1, 0x00000000, 0),
    XC_C("S5", 26, 12, 0xe9, 1, 0x00000000, 0),
    XC_C("S6", 26, 13, 0xe9, 1, 0x00000000, 0),
    XC_C("S7", 26, 14, 0xe9, 1, 0x00000000, 0),
    XC_C("S8", 26, 15, 0xe9, 1, 0x00000000, 0),
    XC_C("TotalPieces", 4, 0, 0xec, 1, 0x00000000, 0),
    XC_C("mDT", 26, 0, 0xf0, 1, 0x00000000, 0),
    XC_C("mNU", 26, 1, 0xf0, 1, 0x00000000, 0),
    XC_C("mWL", 26, 2, 0xf0, 1, 0x00000000, 0),
    XC_C("mGH", 26, 3, 0xf0, 1, 0x00000000, 0),
    XC_C("mA1", 26, 4, 0xf0, 1, 0x00000000, 0),
    XC_C("mA2", 26, 5, 0xf0, 1, 0x00000000, 0),
    XC_C("mBL", 26, 6, 0xf0, 1, 0x00000000, 0),
    XC_C("mSC", 26, 7, 0xf0, 1, 0x00000000, 0),
    XC_C("mS1", 26, 8, 0xf1, 1, 0x00000000, 0),
    XC_C("mS2", 26, 9, 0xf1, 1, 0x00000000, 0),
    XC_C("mS3", 26, 10, 0xf1, 1, 0x00000000, 0),
    XC_C("mS4", 26, 11, 0xf1, 1, 0x00000000, 0),
    XC_C("mDD", 26, 12, 0xf1, 1, 0x00000000, 0),
    XC_C("mKB", 26, 13, 0xf1, 1, 0x00000000, 0),
    XC_C("mSQ", 26, 14, 0xf1, 1, 0x00000000, 0),
    XC_C("mRN", 26, 15, 0xf1, 1, 0x00000000, 0),
    XC_C("dDT", 4, 0, 0xf4, 1, 0x00000000, 0),
    XC_C("dNU", 4, 0, 0xf5, 1, 0x00000000, 0),
    XC_C("dWL", 4, 0, 0xf6, 1, 0x00000000, 0),
    XC_C("dGH", 4, 0, 0xf7, 1, 0x00000000, 0),
    XC_C("dA1", 4, 0, 0xf8, 1, 0x00000000, 0),
    XC_C("dA2", 4, 0, 0xf9, 1, 0x00000000, 0),
    XC_C("dBL", 4, 0, 0xfa, 1, 0x00000000, 0),
    XC_C("dSC", 4, 0, 0xfb, 1, 0x00000000, 0),
    XC_C("dS1", 4, 0, 0xfc, 1, 0x00000000, 0),
    XC_C("dS2", 4, 0, 0xfd, 1, 0x00000000, 0),
    XC_C("dS3", 4, 0, 0xfe, 1, 0x00000000, 0),
    XC_C("dS4", 4, 0, 0xff, 1, 0x00000000, 0),
    XC_C("dDD", 4, 0, 0x100, 1, 0x00000000, 0),
    XC_C("dKB", 4, 0, 0x101, 1, 0x00000000, 0),
    XC_C("dSQ", 4, 0, 0x102, 1, 0x00000000, 0),
    XC_C("dRN", 4, 0, 0x103, 1, 0x00000000, 0),
    XC_C("A1mv", 26, 4, 0x104, 1, 0x00000000, 0),
    XC_C("A2mv", 26, 5, 0x104, 1, 0x00000000, 0),
    XC_C("SCmv", 26, 7, 0x104, 1, 0x00000000, 0),
    XC_C("S1mv", 26, 8, 0x105, 1, 0x00000000, 0),
    XC_C("S2mv", 26, 9, 0x105, 1, 0x00000000, 0),
    XC_C("S3mv", 26, 10, 0x105, 1, 0x00000000, 0),
    XC_C("S4mv", 26, 11, 0x105, 1, 0x00000000, 0),
    XC_C("noGfxHitTest", 26, 0, 0x4, 1, 0x00000000, 0),
    XC_C("htTop", 3, 0, 0x10e, 2, 0x00000000, 0),
    XC_C("htLeft", 3, 0, 0x110, 2, 0x00000000, 0),
    XC_C("htWidth", 3, 0, 0x112, 2, 0x00000000, 0),
    XC_C("htHeight", 3, 0, 0x114, 2, 0x00000000, 0),
    XC_C("restore", 4, 0, 0x130, 1, 0x00000000, 0),
    XC_C("automapCel", 2, 0, 0x118, 4, 0x00000000, 0),
    XC_C("noMap", 26, 1, 0x4, 1, 0x00000000, 0),
    XC_C("noOvly", 26, 2, 0x4, 1, 0x00000000, 0),
    XC_C("isSel", 26, 3, 0x4, 1, 0x00000000, 0),
    XC_C("alSel", 26, 4, 0x4, 1, 0x00000000, 0),
    XC_C("noSel", 26, 5, 0x4, 1, 0x00000000, 0),
    XC_C("shiftSel", 26, 6, 0x4, 1, 0x00000000, 0),
    XC_C("corpseSel", 26, 7, 0x4, 1, 0x00000000, 0),
    XC_C("revive", 26, 8, 0x5, 1, 0x00000000, 0),
    XC_C("isAtt", 26, 9, 0x5, 1, 0x00000000, 0),
    XC_C("large", 26, 11, 0x5, 1, 0x00000000, 0),
    XC_C("small", 26, 10, 0x5, 1, 0x00000000, 0),
    XC_C("soft", 26, 12, 0x5, 1, 0x00000000, 0),
    XC_C("critter", 26, 13, 0x5, 1, 0x00000000, 0),
    XC_C("inert", 26, 17, 0x6, 1, 0x00000000, 0),
    XC_C("objCol", 26, 18, 0x6, 1, 0x00000000, 0),
    XC_C("deadCol", 26, 19, 0x6, 1, 0x00000000, 0),
    XC_C("unflatDead", 26, 20, 0x6, 1, 0x00000000, 0),
    XC_C("shadow", 26, 14, 0x5, 1, 0x00000000, 0),
    XC_C("noUniqueShift", 26, 15, 0x5, 1, 0x00000000, 0),
    XC_C("compositeDeath", 26, 16, 0x6, 1, 0x00000000, 0),
    XC_C("localBlood", 4, 0, 0x11c, 1, 0x00000000, 0),
    XC_C("bleed", 4, 0, 0x11d, 1, 0x00000000, 0),
    XC_C("light", 4, 0, 0x11e, 1, 0x00000000, 0),
    XC_C("light-r", 4, 0, 0x11f, 1, 0x00000000, 0),
    XC_C("light-g", 4, 0, 0x120, 1, 0x00000000, 0),
    XC_C("light-b", 4, 0, 0x121, 1, 0x00000000, 0),
    XC_C("Utrans", 4, 0, 0x122, 1, 0x00000000, 0),
    XC_C("Utrans(N)", 4, 0, 0x123, 1, 0x00000000, 0),
    XC_C("Utrans(H)", 4, 0, 0x124, 1, 0x00000000, 0),
    XC_C("Heart", 9, 0, 0x128, 4, 0x00000000, 0),
    XC_C("BodyPart", 9, 0, 0x12c, 4, 0x00000000, 0),
    XC_C("InfernoLen", 4, 0, 0x108, 1, 0x00000000, 0),
    XC_C("InfernoAnim", 4, 0, 0x109, 1, 0x00000000, 0),
    XC_C("InfernoRollback", 4, 0, 0x10a, 1, 0x00000000, 0),
    XC_C("ResurrectMode", 13, 0, 0x10b, 1, 0x0096bc5c, 0),
    XC_C("ResurrectSkill", 20, 0, 0x10c, 2, 0x0096c7cc, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_montype[] = {
    XC_C("type", 17, 0, 0x0, 2, 0x0096c868, 0),
    XC_C("equiv1", 20, 0, 0x2, 2, 0x0096c868, 0),
    XC_C("equiv2", 20, 0, 0x4, 2, 0x0096c868, 0),
    XC_C("equiv3", 20, 0, 0x6, 2, 0x0096c868, 0),
    XC_C("strsing", 22, 0, 0x8, 2, 0x006117b0, 0),
    XC_C("strplur", 22, 0, 0xa, 2, 0x006117b0, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_overlay[] = {
    XC_C("overlay", 17, 0, 0x0, 2, 0x0096c7e8, 0),
    XC_C("Filename", 1, 64, 0x2, 65, 0x00000000, 0),
    XC_C("version", 3, 0, 0x42, 2, 0x00000000, 0),
    XC_C("Frames", 2, 0, 0x44, 4, 0x00000000, 0),
    XC_C("PreDraw", 4, 0, 0x48, 1, 0x00000000, 0),
    XC_C("1ofN", 2, 0, 0x4c, 4, 0x00000000, 0),
    XC_C("Dir", 4, 0, 0x50, 1, 0x00000000, 0),
    XC_C("Open", 4, 0, 0x51, 1, 0x00000000, 0),
    XC_C("Beta", 4, 0, 0x52, 1, 0x00000000, 0),
    XC_C("Xoffset", 2, 0, 0x54, 4, 0x00000000, 0),
    XC_C("Yoffset", 2, 0, 0x58, 4, 0x00000000, 0),
    XC_C("Height1", 2, 0, 0x5c, 4, 0x00000000, 0),
    XC_C("Height2", 2, 0, 0x60, 4, 0x00000000, 0),
    XC_C("Height3", 2, 0, 0x64, 4, 0x00000000, 0),
    XC_C("Height4", 2, 0, 0x68, 4, 0x00000000, 0),
    XC_C("AnimRate", 2, 0, 0x6c, 4, 0x00000000, 0),
    XC_C("LoopWaitTime", 2, 0, 0x78, 4, 0x00000000, 0),
    XC_C("Trans", 4, 0, 0x7c, 1, 0x00000000, 0),
    XC_C("InitRadius", 2, 0, 0x70, 4, 0x00000000, 0),
    XC_C("Radius", 2, 0, 0x74, 4, 0x00000000, 0),
    XC_C("Red", 4, 0, 0x7d, 1, 0x00000000, 0),
    XC_C("Green", 4, 0, 0x7e, 1, 0x00000000, 0),
    XC_C("Blue", 4, 0, 0x7f, 1, 0x00000000, 0),
    XC_C("NumDirections", 4, 0, 0x80, 1, 0x00000000, 0),
    XC_C("LocalBlood", 4, 0, 0x81, 1, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_properties[] = {
    XC_C("code", 17, 0, 0x0, 2, 0x0096bcd8, 0),
    XC_C("set1", 4, 0, 0x2, 1, 0x00000000, 0),
    XC_C("val1", 3, 0, 0xa, 2, 0x00000000, 0),
    XC_C("func1", 4, 0, 0x18, 1, 0x00000000, 0),
    XC_C("stat1", 20, 0, 0x20, 2, 0x0096c800, 0),
    XC_C("set2", 4, 0, 0x3, 1, 0x00000000, 0),
    XC_C("val2", 3, 0, 0xc, 2, 0x00000000, 0),
    XC_C("func2", 4, 0, 0x19, 1, 0x00000000, 0),
    XC_C("stat2", 20, 0, 0x22, 2, 0x0096c800, 0),
    XC_C("set3", 4, 0, 0x4, 1, 0x00000000, 0),
    XC_C("val3", 3, 0, 0xe, 2, 0x00000000, 0),
    XC_C("func3", 4, 0, 0x1a, 1, 0x00000000, 0),
    XC_C("stat3", 20, 0, 0x24, 2, 0x0096c800, 0),
    XC_C("set4", 4, 0, 0x5, 1, 0x00000000, 0),
    XC_C("val4", 3, 0, 0x10, 2, 0x00000000, 0),
    XC_C("func4", 4, 0, 0x1b, 1, 0x00000000, 0),
    XC_C("stat4", 20, 0, 0x26, 2, 0x0096c800, 0),
    XC_C("set5", 4, 0, 0x6, 1, 0x00000000, 0),
    XC_C("val5", 3, 0, 0x12, 2, 0x00000000, 0),
    XC_C("func5", 4, 0, 0x1c, 1, 0x00000000, 0),
    XC_C("stat5", 20, 0, 0x28, 2, 0x0096c800, 0),
    XC_C("set6", 4, 0, 0x7, 1, 0x00000000, 0),
    XC_C("val6", 3, 0, 0x14, 2, 0x00000000, 0),
    XC_C("func6", 4, 0, 0x1d, 1, 0x00000000, 0),
    XC_C("stat6", 20, 0, 0x2a, 2, 0x0096c800, 0),
    XC_C("set7", 4, 0, 0x8, 1, 0x00000000, 0),
    XC_C("val7", 3, 0, 0x16, 2, 0x00000000, 0),
    XC_C("func7", 4, 0, 0x1e, 1, 0x00000000, 0),
    XC_C("stat7", 20, 0, 0x2c, 2, 0x0096c800, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_setitems[] = {
    XC_C("index", 1, 31, 0x2, 32, 0x00000000, 0),
    XC_C("item", 9, 0, 0x28, 4, 0x00000000, 0),
    XC_C("set", 20, 0, 0x2c, 2, 0x0096c838, 0),
    XC_C("lvl", 3, 0, 0x30, 2, 0x00000000, 0),
    XC_C("lvl req", 3, 0, 0x32, 2, 0x00000000, 0),
    XC_C("rarity", 2, 0, 0x34, 4, 0x00000000, 0),
    XC_C("cost mult", 2, 0, 0x38, 4, 0x00000000, 0),
    XC_C("cost add", 2, 0, 0x3c, 4, 0x00000000, 0),
    XC_C("chrtransform", 13, 0, 0x40, 1, 0x0096c5e4, 0),
    XC_C("invtransform", 13, 0, 0x41, 1, 0x0096c5e4, 0),
    XC_C("flippyfile", 1, 31, 0x42, 32, 0x00000000, 0),
    XC_C("invfile", 1, 31, 0x62, 32, 0x00000000, 0),
    XC_C("dropsound", 20, 0, 0x82, 2, 0x0096bdc8, 0),
    XC_C("dropsfxframe", 4, 0, 0x86, 1, 0x00000000, 0),
    XC_C("usesound", 20, 0, 0x84, 2, 0x0096bdc8, 0),
    XC_C("add func", 4, 0, 0x87, 1, 0x00000000, 0),
    XC_C("prop1", 19, 0, 0x88, 4, 0x0096bcd8, 0),
    XC_C("par1", 25, 0, 0x8c, 4, 0x006336a0, 0),
    XC_C("min1", 2, 0, 0x90, 4, 0x00000000, 0),
    XC_C("max1", 2, 0, 0x94, 4, 0x00000000, 0),
    XC_C("prop2", 19, 0, 0x98, 4, 0x0096bcd8, 0),
    XC_C("par2", 25, 0, 0x9c, 4, 0x006336a0, 0),
    XC_C("min2", 2, 0, 0xa0, 4, 0x00000000, 0),
    XC_C("max2", 2, 0, 0xa4, 4, 0x00000000, 0),
    XC_C("prop3", 19, 0, 0xa8, 4, 0x0096bcd8, 0),
    XC_C("par3", 25, 0, 0xac, 4, 0x006336a0, 0),
    XC_C("min3", 2, 0, 0xb0, 4, 0x00000000, 0),
    XC_C("max3", 2, 0, 0xb4, 4, 0x00000000, 0),
    XC_C("prop4", 19, 0, 0xb8, 4, 0x0096bcd8, 0),
    XC_C("par4", 25, 0, 0xbc, 4, 0x006336a0, 0),
    XC_C("min4", 2, 0, 0xc0, 4, 0x00000000, 0),
    XC_C("max4", 2, 0, 0xc4, 4, 0x00000000, 0),
    XC_C("prop5", 19, 0, 0xc8, 4, 0x0096bcd8, 0),
    XC_C("par5", 25, 0, 0xcc, 4, 0x006336a0, 0),
    XC_C("min5", 2, 0, 0xd0, 4, 0x00000000, 0),
    XC_C("max5", 2, 0, 0xd4, 4, 0x00000000, 0),
    XC_C("prop6", 19, 0, 0xd8, 4, 0x0096bcd8, 0),
    XC_C("par6", 25, 0, 0xdc, 4, 0x006336a0, 0),
    XC_C("min6", 2, 0, 0xe0, 4, 0x00000000, 0),
    XC_C("max6", 2, 0, 0xe4, 4, 0x00000000, 0),
    XC_C("prop7", 19, 0, 0xe8, 4, 0x0096bcd8, 0),
    XC_C("par7", 25, 0, 0xec, 4, 0x006336a0, 0),
    XC_C("min7", 2, 0, 0xf0, 4, 0x00000000, 0),
    XC_C("max7", 2, 0, 0xf4, 4, 0x00000000, 0),
    XC_C("prop8", 19, 0, 0xf8, 4, 0x0096bcd8, 0),
    XC_C("par8", 25, 0, 0xfc, 4, 0x006336a0, 0),
    XC_C("min8", 2, 0, 0x100, 4, 0x00000000, 0),
    XC_C("max8", 2, 0, 0x104, 4, 0x00000000, 0),
    XC_C("prop9", 19, 0, 0x108, 4, 0x0096bcd8, 0),
    XC_C("par9", 25, 0, 0x10c, 4, 0x006336a0, 0),
    XC_C("min9", 2, 0, 0x110, 4, 0x00000000, 0),
    XC_C("max9", 2, 0, 0x114, 4, 0x00000000, 0),
    XC_C("aprop1a", 19, 0, 0x118, 4, 0x0096bcd8, 0),
    XC_C("apar1a", 25, 0, 0x11c, 4, 0x006336a0, 0),
    XC_C("amin1a", 2, 0, 0x120, 4, 0x00000000, 0),
    XC_C("amax1a", 2, 0, 0x124, 4, 0x00000000, 0),
    XC_C("aprop1b", 19, 0, 0x128, 4, 0x0096bcd8, 0),
    XC_C("apar1b", 25, 0, 0x12c, 4, 0x006336a0, 0),
    XC_C("amin1b", 2, 0, 0x130, 4, 0x00000000, 0),
    XC_C("amax1b", 2, 0, 0x134, 4, 0x00000000, 0),
    XC_C("aprop2a", 19, 0, 0x138, 4, 0x0096bcd8, 0),
    XC_C("apar2a", 25, 0, 0x13c, 4, 0x006336a0, 0),
    XC_C("amin2a", 2, 0, 0x140, 4, 0x00000000, 0),
    XC_C("amax2a", 2, 0, 0x144, 4, 0x00000000, 0),
    XC_C("aprop2b", 19, 0, 0x148, 4, 0x0096bcd8, 0),
    XC_C("apar2b", 25, 0, 0x14c, 4, 0x006336a0, 0),
    XC_C("amin2b", 2, 0, 0x150, 4, 0x00000000, 0),
    XC_C("amax2b", 2, 0, 0x154, 4, 0x00000000, 0),
    XC_C("aprop3a", 19, 0, 0x158, 4, 0x0096bcd8, 0),
    XC_C("apar3a", 25, 0, 0x15c, 4, 0x006336a0, 0),
    XC_C("amin3a", 2, 0, 0x160, 4, 0x00000000, 0),
    XC_C("amax3a", 2, 0, 0x164, 4, 0x00000000, 0),
    XC_C("aprop3b", 19, 0, 0x168, 4, 0x0096bcd8, 0),
    XC_C("apar3b", 25, 0, 0x16c, 4, 0x006336a0, 0),
    XC_C("amin3b", 2, 0, 0x170, 4, 0x00000000, 0),
    XC_C("amax3b", 2, 0, 0x174, 4, 0x00000000, 0),
    XC_C("aprop4a", 19, 0, 0x178, 4, 0x0096bcd8, 0),
    XC_C("apar4a", 25, 0, 0x17c, 4, 0x006336a0, 0),
    XC_C("amin4a", 2, 0, 0x180, 4, 0x00000000, 0),
    XC_C("amax4a", 2, 0, 0x184, 4, 0x00000000, 0),
    XC_C("aprop4b", 19, 0, 0x188, 4, 0x0096bcd8, 0),
    XC_C("apar4b", 25, 0, 0x18c, 4, 0x006336a0, 0),
    XC_C("amin4b", 2, 0, 0x190, 4, 0x00000000, 0),
    XC_C("amax4b", 2, 0, 0x194, 4, 0x00000000, 0),
    XC_C("aprop5a", 19, 0, 0x198, 4, 0x0096bcd8, 0),
    XC_C("apar5a", 25, 0, 0x19c, 4, 0x006336a0, 0),
    XC_C("amin5a", 2, 0, 0x1a0, 4, 0x00000000, 0),
    XC_C("amax5a", 2, 0, 0x1a4, 4, 0x00000000, 0),
    XC_C("aprop5b", 19, 0, 0x1a8, 4, 0x0096bcd8, 0),
    XC_C("apar5b", 25, 0, 0x1ac, 4, 0x006336a0, 0),
    XC_C("amin5b", 2, 0, 0x1b0, 4, 0x00000000, 0),
    XC_C("amax5b", 2, 0, 0x1b4, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_skillcalc[] = {
    XC_C("code", 10, 0, 0x0, 4, 0x0096bc6c, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_skilldesc[] = {
    XC_C("skilldesc", 17, 0, 0x0, 2, 0x0096c7c0, 0),
    XC_C("skillpage", 4, 0, 0x2, 1, 0x00000000, 0),
    XC_C("skillrow", 4, 0, 0x3, 1, 0x00000000, 0),
    XC_C("skillcolumn", 4, 0, 0x4, 1, 0x00000000, 0),
    XC_C("ListRow", 4, 0, 0x5, 1, 0x00000000, 0),
    XC_C("ListPool", 4, 0, 0x6, 1, 0x00000000, 0),
    XC_C("iconcel", 4, 0, 0x7, 1, 0x00000000, 0),
    XC_C("str name", 22, 0, 0x8, 2, 0x006117b0, 0),
    XC_C("str short", 22, 0, 0xa, 2, 0x006117b0, 0),
    XC_C("str long", 22, 0, 0xc, 2, 0x006117b0, 0),
    XC_C("str alt", 22, 0, 0xe, 2, 0x006117b0, 0),
    XC_C("str mana", 22, 0, 0x10, 2, 0x006117b0, 0),
    XC_C("descdam", 3, 0, 0x12, 2, 0x00000000, 0),
    XC_C("descatt", 3, 0, 0x14, 2, 0x00000000, 0),
    XC_C("ddam calc1", 25, 0, 0x18, 4, 0x00611c70, 0),
    XC_C("ddam calc2", 25, 0, 0x1c, 4, 0x00611c70, 0),
    XC_C("p1dmelem", 13, 0, 0x20, 1, 0x0096bc4c, 0),
    XC_C("p1dmmin", 25, 0, 0x24, 4, 0x00611c70, 0),
    XC_C("p1dmmax", 25, 0, 0x30, 4, 0x00611c70, 0),
    XC_C("p2dmelem", 13, 0, 0x21, 1, 0x0096bc4c, 0),
    XC_C("p2dmmin", 25, 0, 0x28, 4, 0x00611c70, 0),
    XC_C("p2dmmax", 25, 0, 0x34, 4, 0x00611c70, 0),
    XC_C("p3dmelem", 13, 0, 0x22, 1, 0x0096bc4c, 0),
    XC_C("p3dmmin", 25, 0, 0x2c, 4, 0x00611c70, 0),
    XC_C("p3dmmax", 25, 0, 0x38, 4, 0x00611c70, 0),
    XC_C("descmissile1", 20, 0, 0x3c, 2, 0x0096c798, 0),
    XC_C("descmissile2", 20, 0, 0x3e, 2, 0x0096c798, 0),
    XC_C("descmissile3", 20, 0, 0x40, 2, 0x0096c798, 0),
    XC_C("descline1", 4, 0, 0x42, 1, 0x00000000, 0),
    XC_C("desctexta1", 22, 0, 0x54, 2, 0x006117b0, 0),
    XC_C("desctextb1", 22, 0, 0x76, 2, 0x006117b0, 0),
    XC_C("desccalca1", 25, 0, 0x98, 4, 0x00611c70, 0),
    XC_C("desccalcb1", 25, 0, 0xdc, 4, 0x00611c70, 0),
    XC_C("descline2", 4, 0, 0x43, 1, 0x00000000, 0),
    XC_C("desctexta2", 22, 0, 0x56, 2, 0x006117b0, 0),
    XC_C("desctextb2", 22, 0, 0x78, 2, 0x006117b0, 0),
    XC_C("desccalca2", 25, 0, 0x9c, 4, 0x00611c70, 0),
    XC_C("desccalcb2", 25, 0, 0xe0, 4, 0x00611c70, 0),
    XC_C("descline3", 4, 0, 0x44, 1, 0x00000000, 0),
    XC_C("desctexta3", 22, 0, 0x58, 2, 0x006117b0, 0),
    XC_C("desctextb3", 22, 0, 0x7a, 2, 0x006117b0, 0),
    XC_C("desccalca3", 25, 0, 0xa0, 4, 0x00611c70, 0),
    XC_C("desccalcb3", 25, 0, 0xe4, 4, 0x00611c70, 0),
    XC_C("descline4", 4, 0, 0x45, 1, 0x00000000, 0),
    XC_C("desctexta4", 22, 0, 0x5a, 2, 0x006117b0, 0),
    XC_C("desctextb4", 22, 0, 0x7c, 2, 0x006117b0, 0),
    XC_C("desccalca4", 25, 0, 0xa4, 4, 0x00611c70, 0),
    XC_C("desccalcb4", 25, 0, 0xe8, 4, 0x00611c70, 0),
    XC_C("descline5", 4, 0, 0x46, 1, 0x00000000, 0),
    XC_C("desctexta5", 22, 0, 0x5c, 2, 0x006117b0, 0),
    XC_C("desctextb5", 22, 0, 0x7e, 2, 0x006117b0, 0),
    XC_C("desccalca5", 25, 0, 0xa8, 4, 0x00611c70, 0),
    XC_C("desccalcb5", 25, 0, 0xec, 4, 0x00611c70, 0),
    XC_C("descline6", 4, 0, 0x47, 1, 0x00000000, 0),
    XC_C("desctexta6", 22, 0, 0x5e, 2, 0x006117b0, 0),
    XC_C("desctextb6", 22, 0, 0x80, 2, 0x006117b0, 0),
    XC_C("desccalca6", 25, 0, 0xac, 4, 0x00611c70, 0),
    XC_C("desccalcb6", 25, 0, 0xf0, 4, 0x00611c70, 0),
    XC_C("dsc2line1", 4, 0, 0x48, 1, 0x00000000, 0),
    XC_C("dsc2texta1", 22, 0, 0x60, 2, 0x006117b0, 0),
    XC_C("dsc2textb1", 22, 0, 0x82, 2, 0x006117b0, 0),
    XC_C("dsc2calca1", 25, 0, 0xb0, 4, 0x00611c70, 0),
    XC_C("dsc2calcb1", 25, 0, 0xf4, 4, 0x00611c70, 0),
    XC_C("dsc2line2", 4, 0, 0x49, 1, 0x00000000, 0),
    XC_C("dsc2texta2", 22, 0, 0x62, 2, 0x006117b0, 0),
    XC_C("dsc2textb2", 22, 0, 0x84, 2, 0x006117b0, 0),
    XC_C("dsc2calca2", 25, 0, 0xb4, 4, 0x00611c70, 0),
    XC_C("dsc2calcb2", 25, 0, 0xf8, 4, 0x00611c70, 0),
    XC_C("dsc2line3", 4, 0, 0x4a, 1, 0x00000000, 0),
    XC_C("dsc2texta3", 22, 0, 0x64, 2, 0x006117b0, 0),
    XC_C("dsc2textb3", 22, 0, 0x86, 2, 0x006117b0, 0),
    XC_C("dsc2calca3", 25, 0, 0xb8, 4, 0x00611c70, 0),
    XC_C("dsc2calcb3", 25, 0, 0xfc, 4, 0x00611c70, 0),
    XC_C("dsc2line4", 4, 0, 0x4b, 1, 0x00000000, 0),
    XC_C("dsc2texta4", 22, 0, 0x66, 2, 0x006117b0, 0),
    XC_C("dsc2textb4", 22, 0, 0x88, 2, 0x006117b0, 0),
    XC_C("dsc2calca4", 25, 0, 0xbc, 4, 0x00611c70, 0),
    XC_C("dsc2calcb4", 25, 0, 0x100, 4, 0x00611c70, 0),
    XC_C("dsc3line1", 4, 0, 0x4c, 1, 0x00000000, 0),
    XC_C("dsc3texta1", 22, 0, 0x68, 2, 0x006117b0, 0),
    XC_C("dsc3textb1", 22, 0, 0x8a, 2, 0x006117b0, 0),
    XC_C("dsc3calca1", 25, 0, 0xc0, 4, 0x00611c70, 0),
    XC_C("dsc3calcb1", 25, 0, 0x104, 4, 0x00611c70, 0),
    XC_C("dsc3line2", 4, 0, 0x4d, 1, 0x00000000, 0),
    XC_C("dsc3texta2", 22, 0, 0x6a, 2, 0x006117b0, 0),
    XC_C("dsc3textb2", 22, 0, 0x8c, 2, 0x006117b0, 0),
    XC_C("dsc3calca2", 25, 0, 0xc4, 4, 0x00611c70, 0),
    XC_C("dsc3calcb2", 25, 0, 0x108, 4, 0x00611c70, 0),
    XC_C("dsc3line3", 4, 0, 0x4e, 1, 0x00000000, 0),
    XC_C("dsc3texta3", 22, 0, 0x6c, 2, 0x006117b0, 0),
    XC_C("dsc3textb3", 22, 0, 0x8e, 2, 0x006117b0, 0),
    XC_C("dsc3calca3", 25, 0, 0xc8, 4, 0x00611c70, 0),
    XC_C("dsc3calcb3", 25, 0, 0x10c, 4, 0x00611c70, 0),
    XC_C("dsc3line4", 4, 0, 0x4f, 1, 0x00000000, 0),
    XC_C("dsc3texta4", 22, 0, 0x6e, 2, 0x006117b0, 0),
    XC_C("dsc3textb4", 22, 0, 0x90, 2, 0x006117b0, 0),
    XC_C("dsc3calca4", 25, 0, 0xcc, 4, 0x00611c70, 0),
    XC_C("dsc3calcb4", 25, 0, 0x110, 4, 0x00611c70, 0),
    XC_C("dsc3line5", 4, 0, 0x50, 1, 0x00000000, 0),
    XC_C("dsc3texta5", 22, 0, 0x70, 2, 0x006117b0, 0),
    XC_C("dsc3textb5", 22, 0, 0x92, 2, 0x006117b0, 0),
    XC_C("dsc3calca5", 25, 0, 0xd0, 4, 0x00611c70, 0),
    XC_C("dsc3calcb5", 25, 0, 0x114, 4, 0x00611c70, 0),
    XC_C("dsc3line6", 4, 0, 0x51, 1, 0x00000000, 0),
    XC_C("dsc3texta6", 22, 0, 0x72, 2, 0x006117b0, 0),
    XC_C("dsc3textb6", 22, 0, 0x94, 2, 0x006117b0, 0),
    XC_C("dsc3calca6", 25, 0, 0xd4, 4, 0x00611c70, 0),
    XC_C("dsc3calcb6", 25, 0, 0x118, 4, 0x00611c70, 0),
    XC_C("dsc3line7", 4, 0, 0x52, 1, 0x00000000, 0),
    XC_C("dsc3texta7", 22, 0, 0x74, 2, 0x006117b0, 0),
    XC_C("dsc3textb7", 22, 0, 0x96, 2, 0x006117b0, 0),
    XC_C("dsc3calca7", 25, 0, 0xd8, 4, 0x00611c70, 0),
    XC_C("dsc3calcb7", 25, 0, 0x11c, 4, 0x00611c70, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_skills[] = {
    XC_C("skill", 17, 0, 0x0, 2, 0x0096c7cc, 0),
    XC_C("charclass", 13, 0, 0xc, 1, 0x0096bc34, 0),
    XC_C("skilldesc", 20, 0, 0x194, 2, 0x0096c7c0, 0),
    XC_C("srvstfunc", 3, 0, 0x2c, 2, 0x00000000, 0),
    XC_C("srvdofunc", 3, 0, 0x2e, 2, 0x00000000, 0),
    XC_C("srvprgfunc1", 3, 0, 0x30, 2, 0x00000000, 0),
    XC_C("srvprgfunc2", 3, 0, 0x32, 2, 0x00000000, 0),
    XC_C("srvprgfunc3", 3, 0, 0x34, 2, 0x00000000, 0),
    XC_C("prgcalc1", 25, 0, 0x38, 4, 0x00611bd0, 0),
    XC_C("prgcalc2", 25, 0, 0x3c, 4, 0x00611bd0, 0),
    XC_C("prgcalc3", 25, 0, 0x40, 4, 0x00611bd0, 0),
    XC_C("prgdam", 4, 0, 0x44, 1, 0x00000000, 0),
    XC_C("srvmissile", 20, 0, 0x46, 2, 0x0096c798, 0),
    XC_C("srvmissilea", 20, 0, 0x48, 2, 0x0096c798, 0),
    XC_C("srvmissileb", 20, 0, 0x4a, 2, 0x0096c798, 0),
    XC_C("srvmissilec", 20, 0, 0x4c, 2, 0x0096c798, 0),
    XC_C("srvoverlay", 20, 0, 0x4e, 2, 0x0096c7e8, 0),
    XC_C("lob", 26, 1, 0x4, 1, 0x00000000, 0),
    XC_C("decquant", 26, 0, 0x4, 1, 0x00000000, 0),
    XC_C("immediate", 26, 15, 0x5, 1, 0x00000000, 0),
    XC_C("aurafilter", 2, 0, 0x50, 4, 0x00000000, 0),
    XC_C("aurastate", 20, 0, 0x80, 2, 0x0096bcf0, 0),
    XC_C("auratargetstate", 20, 0, 0x82, 2, 0x0096bcf0, 0),
    XC_C("auralencalc", 25, 0, 0x60, 4, 0x00611bd0, 0),
    XC_C("aurarangecalc", 25, 0, 0x64, 4, 0x00611bd0, 0),
    XC_C("aurastat1", 20, 0, 0x54, 2, 0x0096c800, 0),
    XC_C("aurastatcalc1", 25, 0, 0x68, 4, 0x00611bd0, 0),
    XC_C("aurastat2", 20, 0, 0x56, 2, 0x0096c800, 0),
    XC_C("aurastatcalc2", 25, 0, 0x6c, 4, 0x00611bd0, 0),
    XC_C("aurastat3", 20, 0, 0x58, 2, 0x0096c800, 0),
    XC_C("aurastatcalc3", 25, 0, 0x70, 4, 0x00611bd0, 0),
    XC_C("aurastat4", 20, 0, 0x5a, 2, 0x0096c800, 0),
    XC_C("aurastatcalc4", 25, 0, 0x74, 4, 0x00611bd0, 0),
    XC_C("aurastat5", 20, 0, 0x5c, 2, 0x0096c800, 0),
    XC_C("aurastatcalc5", 25, 0, 0x78, 4, 0x00611bd0, 0),
    XC_C("aurastat6", 20, 0, 0x5e, 2, 0x0096c800, 0),
    XC_C("aurastatcalc6", 25, 0, 0x7c, 4, 0x00611bd0, 0),
    XC_C("auraevent1", 20, 0, 0x84, 2, 0x0096bca8, 0),
    XC_C("auraeventfunc1", 3, 0, 0x8a, 2, 0x00000000, 0),
    XC_C("auraevent2", 20, 0, 0x86, 2, 0x0096bca8, 0),
    XC_C("auraeventfunc2", 3, 0, 0x8c, 2, 0x00000000, 0),
    XC_C("auraevent3", 20, 0, 0x88, 2, 0x0096bca8, 0),
    XC_C("auraeventfunc3", 3, 0, 0x8e, 2, 0x00000000, 0),
    XC_C("auratgtevent", 20, 0, 0x90, 2, 0x0096bca8, 0),
    XC_C("auratgteventfunc", 3, 0, 0x92, 2, 0x00000000, 0),
    XC_C("passivestate", 20, 0, 0x94, 2, 0x0096bcf0, 0),
    XC_C("passiveitype", 15, 0, 0x96, 2, 0x0096c824, 0),
    XC_C("passivestat1", 20, 0, 0x98, 2, 0x0096c800, 0),
    XC_C("passivecalc1", 25, 0, 0xa4, 4, 0x00611bd0, 0),
    XC_C("passivestat2", 20, 0, 0x9a, 2, 0x0096c800, 0),
    XC_C("passivecalc2", 25, 0, 0xa8, 4, 0x00611bd0, 0),
    XC_C("passivestat3", 20, 0, 0x9c, 2, 0x0096c800, 0),
    XC_C("passivecalc3", 25, 0, 0xac, 4, 0x00611bd0, 0),
    XC_C("passivestat4", 20, 0, 0x9e, 2, 0x0096c800, 0),
    XC_C("passivecalc4", 25, 0, 0xb0, 4, 0x00611bd0, 0),
    XC_C("passivestat5", 20, 0, 0xa0, 2, 0x0096c800, 0),
    XC_C("passivecalc5", 25, 0, 0xb4, 4, 0x00611bd0, 0),
    XC_C("passiveevent", 20, 0, 0xb8, 2, 0x0096bca8, 0),
    XC_C("passiveeventfunc", 3, 0, 0xba, 2, 0x00000000, 0),
    XC_C("summon", 20, 0, 0xbc, 2, 0x0096c6ac, 0),
    XC_C("pettype", 21, 0, 0xbe, 1, 0x0096c81c, 0),
    XC_C("summode", 13, 0, 0xbf, 1, 0x0096bc5c, 0),
    XC_C("petmax", 25, 0, 0xc0, 4, 0x00611bd0, 0),
    XC_C("sumskill1", 20, 0, 0xc4, 2, 0x0096c7cc, 0),
    XC_C("sumsk1calc", 25, 0, 0xd0, 4, 0x00611bd0, 0),
    XC_C("sumskill2", 20, 0, 0xc6, 2, 0x0096c7cc, 0),
    XC_C("sumsk2calc", 25, 0, 0xd4, 4, 0x00611bd0, 0),
    XC_C("sumskill3", 20, 0, 0xc8, 2, 0x0096c7cc, 0),
    XC_C("sumsk3calc", 25, 0, 0xd8, 4, 0x00611bd0, 0),
    XC_C("sumskill4", 20, 0, 0xca, 2, 0x0096c7cc, 0),
    XC_C("sumsk4calc", 25, 0, 0xdc, 4, 0x00611bd0, 0),
    XC_C("sumskill5", 20, 0, 0xcc, 2, 0x0096c7cc, 0),
    XC_C("sumsk5calc", 25, 0, 0xe0, 4, 0x00611bd0, 0),
    XC_C("sumumod", 3, 0, 0xe4, 2, 0x00000000, 0),
    XC_C("sumoverlay", 20, 0, 0xe6, 2, 0x0096c7e8, 0),
    XC_C("cltmissile", 20, 0, 0xe8, 2, 0x0096c798, 0),
    XC_C("cltmissilea", 20, 0, 0xea, 2, 0x0096c798, 0),
    XC_C("cltmissileb", 20, 0, 0xec, 2, 0x0096c798, 0),
    XC_C("cltmissilec", 20, 0, 0xee, 2, 0x0096c798, 0),
    XC_C("cltmissiled", 20, 0, 0xf0, 2, 0x0096c798, 0),
    XC_C("cltstfunc", 3, 0, 0xf2, 2, 0x00000000, 0),
    XC_C("cltdofunc", 3, 0, 0xf4, 2, 0x00000000, 0),
    XC_C("cltprgfunc1", 3, 0, 0xf6, 2, 0x00000000, 0),
    XC_C("cltprgfunc2", 3, 0, 0xf8, 2, 0x00000000, 0),
    XC_C("cltprgfunc3", 3, 0, 0xfa, 2, 0x00000000, 0),
    XC_C("stsuccessonly", 26, 12, 0x5, 1, 0x00000000, 0),
    XC_C("stsound", 20, 0, 0xfc, 2, 0x0096bdc8, 0),
    XC_C("stsoundclass", 20, 0, 0xfe, 2, 0x0096bdc8, 0),
    XC_C("stsounddelay", 26, 13, 0x5, 1, 0x00000000, 0),
    XC_C("weaponsnd", 26, 14, 0x5, 1, 0x00000000, 0),
    XC_C("dosound", 20, 0, 0x100, 2, 0x0096bdc8, 0),
    XC_C("dosound a", 20, 0, 0x102, 2, 0x0096bdc8, 0),
    XC_C("dosound b", 20, 0, 0x104, 2, 0x0096bdc8, 0),
    XC_C("tgtsound", 20, 0, 0x10a, 2, 0x0096bdc8, 0),
    XC_C("tgtoverlay", 20, 0, 0x108, 2, 0x0096c7e8, 0),
    XC_C("castoverlay", 20, 0, 0x106, 2, 0x0096c7e8, 0),
    XC_C("cltoverlaya", 20, 0, 0x110, 2, 0x0096c7e8, 0),
    XC_C("cltoverlayb", 20, 0, 0x112, 2, 0x0096c7e8, 0),
    XC_C("prgsound", 20, 0, 0x10e, 2, 0x0096bdc8, 0),
    XC_C("prgoverlay", 20, 0, 0x10c, 2, 0x0096c7e8, 0),
    XC_C("cltcalc1", 25, 0, 0x114, 4, 0x00611bd0, 0),
    XC_C("cltcalc2", 25, 0, 0x118, 4, 0x00611bd0, 0),
    XC_C("cltcalc3", 25, 0, 0x11c, 4, 0x00611bd0, 0),
    XC_C("warp", 26, 38, 0x8, 1, 0x00000000, 0),
    XC_C("anim", 13, 0, 0x10, 1, 0x0096bc64, 0),
    XC_C("seqtrans", 13, 0, 0x12, 1, 0x0096bc64, 0),
    XC_C("monanim", 13, 0, 0x11, 1, 0x0096bc5c, 0),
    XC_C("seqnum", 4, 0, 0x13, 1, 0x00000000, 0),
    XC_C("seqinput", 4, 0, 0x16, 1, 0x00000000, 0),
    XC_C("range", 13, 0, 0x14, 1, 0x96000001, 0),  /* exe EBP-0x4 slot */
    XC_C("weapsel", 4, 0, 0x168, 1, 0x00000000, 0),
    XC_C("itypea1", 15, 0, 0x18, 2, 0x0096c824, 0),
    XC_C("itypea2", 15, 0, 0x1a, 2, 0x0096c824, 0),
    XC_C("itypea3", 15, 0, 0x1c, 2, 0x0096c824, 0),
    XC_C("etypea1", 15, 0, 0x24, 2, 0x0096c824, 0),
    XC_C("etypea2", 15, 0, 0x26, 2, 0x0096c824, 0),
    XC_C("itypeb1", 15, 0, 0x1e, 2, 0x0096c824, 0),
    XC_C("itypeb2", 15, 0, 0x20, 2, 0x0096c824, 0),
    XC_C("itypeb3", 15, 0, 0x22, 2, 0x0096c824, 0),
    XC_C("etypeb1", 15, 0, 0x28, 2, 0x0096c824, 0),
    XC_C("etypeb2", 15, 0, 0x2a, 2, 0x0096c824, 0),
    XC_C("maxlvl", 3, 0, 0x12c, 2, 0x00000000, 0),
    XC_C("progressive", 26, 2, 0x4, 1, 0x00000000, 0),
    XC_C("finishing", 26, 3, 0x4, 1, 0x00000000, 0),
    XC_C("prgstack", 26, 7, 0x4, 1, 0x00000000, 0),
    XC_C("InTown", 26, 8, 0x5, 1, 0x00000000, 0),
    XC_C("ResultFlags", 3, 0, 0x12e, 2, 0x00000000, 0),
    XC_C("HitFlags", 8, 0, 0x130, 4, 0x00000000, 0),
    XC_C("HitClass", 8, 0, 0x134, 4, 0x00000000, 0),
    XC_C("Kick", 26, 9, 0x5, 1, 0x00000000, 0),
    XC_C("passive", 26, 4, 0x4, 1, 0x00000000, 0),
    XC_C("aura", 26, 5, 0x4, 1, 0x00000000, 0),
    XC_C("periodic", 26, 6, 0x4, 1, 0x00000000, 0),
    XC_C("perdelay", 25, 0, 0x128, 4, 0x00611bd0, 0),
    XC_C("general", 26, 35, 0x8, 1, 0x00000000, 0),
    XC_C("scroll", 26, 36, 0x8, 1, 0x00000000, 0),
    XC_C("ItemEffect", 3, 0, 0x16a, 2, 0x00000000, 0),
    XC_C("ItemCltEffect", 3, 0, 0x16c, 2, 0x00000000, 0),
    XC_C("ItemTgtDo", 26, 29, 0x7, 1, 0x00000000, 0),
    XC_C("ItemCheckStart", 26, 33, 0x8, 1, 0x00000000, 0),
    XC_C("ItemCltCheckStart", 26, 34, 0x8, 1, 0x00000000, 0),
    XC_C("ItemTarget", 4, 0, 0x120, 1, 0x00000000, 0),
    XC_C("ItemCastSound", 20, 0, 0x122, 2, 0x0096bdc8, 0),
    XC_C("ItemCastOverlay", 20, 0, 0x124, 2, 0x0096c7e8, 0),
    XC_C("InGame", 26, 10, 0x5, 1, 0x00000000, 0),
    XC_C("lineofsight", 4, 0, 0x18f, 1, 0x00000000, 0),
    XC_C("attackrank", 4, 0, 0x18e, 1, 0x00000000, 0),
    XC_C("noammo", 26, 16, 0x6, 1, 0x00000000, 0),
    XC_C("enhanceable", 26, 17, 0x6, 1, 0x00000000, 0),
    XC_C("durability", 26, 18, 0x6, 1, 0x00000000, 0),
    XC_C("UseAttackRate", 26, 19, 0x6, 1, 0x00000000, 0),
    XC_C("SelectProc", 4, 0, 0x15, 1, 0x00000000, 0),
    XC_C("TargetableOnly", 26, 20, 0x6, 1, 0x00000000, 0),
    XC_C("SearchEnemyXY", 26, 21, 0x6, 1, 0x00000000, 0),
    XC_C("SearchEnemyNear", 26, 22, 0x6, 1, 0x00000000, 0),
    XC_C("SearchOpenXY", 26, 23, 0x6, 1, 0x00000000, 0),
    XC_C("TargetCorpse", 26, 24, 0x7, 1, 0x00000000, 0),
    XC_C("TargetPet", 26, 25, 0x7, 1, 0x00000000, 0),
    XC_C("TargetAlly", 26, 26, 0x7, 1, 0x00000000, 0),
    XC_C("TargetItem", 26, 27, 0x7, 1, 0x00000000, 0),
    XC_C("AttackNoMana", 26, 28, 0x7, 1, 0x00000000, 0),
    XC_C("leftskill", 26, 30, 0x7, 1, 0x00000000, 0),
    XC_C("interrupt", 26, 31, 0x7, 1, 0x00000000, 0),
    XC_C("TgtPlaceCheck", 26, 32, 0x8, 1, 0x00000000, 0),
    XC_C("repeat", 26, 11, 0x5, 1, 0x00000000, 0),
    XC_C("skpoints", 25, 0, 0x170, 4, 0x00611bd0, 0),
    XC_C("reqlevel", 3, 0, 0x174, 2, 0x00000000, 0),
    XC_C("reqstr", 3, 0, 0x176, 2, 0x00000000, 0),
    XC_C("reqdex", 3, 0, 0x178, 2, 0x00000000, 0),
    XC_C("reqint", 3, 0, 0x17a, 2, 0x00000000, 0),
    XC_C("reqvit", 3, 0, 0x17c, 2, 0x00000000, 0),
    XC_C("reqskill1", 20, 0, 0x17e, 2, 0x0096c7cc, 0),
    XC_C("reqskill2", 20, 0, 0x180, 2, 0x0096c7cc, 0),
    XC_C("reqskill3", 20, 0, 0x182, 2, 0x0096c7cc, 0),
    XC_C("delay", 25, 0, 0x190, 4, 0x00611bd0, 0),
    XC_C("usemanaondo", 26, 37, 0x8, 1, 0x00000000, 0),
    XC_C("startmana", 3, 0, 0x184, 2, 0x00000000, 0),
    XC_C("minmana", 3, 0, 0x186, 2, 0x00000000, 0),
    XC_C("manashift", 3, 0, 0x188, 2, 0x00000000, 0),
    XC_C("mana", 3, 0, 0x18a, 2, 0x00000000, 0),
    XC_C("lvlmana", 3, 0, 0x18c, 2, 0x00000000, 0),
    XC_C("Param1", 2, 0, 0x148, 4, 0x00000000, 0),
    XC_C("Param2", 2, 0, 0x14c, 4, 0x00000000, 0),
    XC_C("Param3", 2, 0, 0x150, 4, 0x00000000, 0),
    XC_C("Param4", 2, 0, 0x154, 4, 0x00000000, 0),
    XC_C("Param5", 2, 0, 0x158, 4, 0x00000000, 0),
    XC_C("Param6", 2, 0, 0x15c, 4, 0x00000000, 0),
    XC_C("Param7", 2, 0, 0x160, 4, 0x00000000, 0),
    XC_C("Param8", 2, 0, 0x164, 4, 0x00000000, 0),
    XC_C("calc1", 25, 0, 0x138, 4, 0x00611bd0, 0),
    XC_C("calc2", 25, 0, 0x13c, 4, 0x00611bd0, 0),
    XC_C("calc3", 25, 0, 0x140, 4, 0x00611bd0, 0),
    XC_C("calc4", 25, 0, 0x144, 4, 0x00611bd0, 0),
    XC_C("ToHit", 2, 0, 0x198, 4, 0x00000000, 0),
    XC_C("LevToHit", 2, 0, 0x19c, 4, 0x00000000, 0),
    XC_C("ToHitCalc", 25, 0, 0x1a0, 4, 0x00611bd0, 0),
    XC_C("HitShift", 4, 0, 0x1a4, 1, 0x00000000, 0),
    XC_C("SrcDam", 4, 0, 0x1a5, 1, 0x00000000, 0),
    XC_C("MinDam", 2, 0, 0x1a8, 4, 0x00000000, 0),
    XC_C("MinLevDam1", 2, 0, 0x1b0, 4, 0x00000000, 0),
    XC_C("MinLevDam2", 2, 0, 0x1b4, 4, 0x00000000, 0),
    XC_C("MinLevDam3", 2, 0, 0x1b8, 4, 0x00000000, 0),
    XC_C("MinLevDam4", 2, 0, 0x1bc, 4, 0x00000000, 0),
    XC_C("MinLevDam5", 2, 0, 0x1c0, 4, 0x00000000, 0),
    XC_C("MaxDam", 2, 0, 0x1ac, 4, 0x00000000, 0),
    XC_C("MaxLevDam1", 2, 0, 0x1c4, 4, 0x00000000, 0),
    XC_C("MaxLevDam2", 2, 0, 0x1c8, 4, 0x00000000, 0),
    XC_C("MaxLevDam3", 2, 0, 0x1cc, 4, 0x00000000, 0),
    XC_C("MaxLevDam4", 2, 0, 0x1d0, 4, 0x00000000, 0),
    XC_C("MaxLevDam5", 2, 0, 0x1d4, 4, 0x00000000, 0),
    XC_C("DmgSymPerCalc", 25, 0, 0x1d8, 4, 0x00611bd0, 0),
    XC_C("EType", 13, 0, 0x1dc, 1, 0x0096bc4c, 0),
    XC_C("EMin", 2, 0, 0x1e0, 4, 0x00000000, 0),
    XC_C("EMinLev1", 2, 0, 0x1e8, 4, 0x00000000, 0),
    XC_C("EMinLev2", 2, 0, 0x1ec, 4, 0x00000000, 0),
    XC_C("EMinLev3", 2, 0, 0x1f0, 4, 0x00000000, 0),
    XC_C("EMinLev4", 2, 0, 0x1f4, 4, 0x00000000, 0),
    XC_C("EMinLev5", 2, 0, 0x1f8, 4, 0x00000000, 0),
    XC_C("EMax", 2, 0, 0x1e4, 4, 0x00000000, 0),
    XC_C("EMaxLev1", 2, 0, 0x1fc, 4, 0x00000000, 0),
    XC_C("EMaxLev2", 2, 0, 0x200, 4, 0x00000000, 0),
    XC_C("EMaxLev3", 2, 0, 0x204, 4, 0x00000000, 0),
    XC_C("EMaxLev4", 2, 0, 0x208, 4, 0x00000000, 0),
    XC_C("EMaxLev5", 2, 0, 0x20c, 4, 0x00000000, 0),
    XC_C("EDmgSymPerCalc", 25, 0, 0x210, 4, 0x00611bd0, 0),
    XC_C("ELen", 2, 0, 0x214, 4, 0x00000000, 0),
    XC_C("ELevLen1", 2, 0, 0x218, 4, 0x00000000, 0),
    XC_C("ELevLen2", 2, 0, 0x21c, 4, 0x00000000, 0),
    XC_C("ELevLen3", 2, 0, 0x220, 4, 0x00000000, 0),
    XC_C("ELenSymPerCalc", 25, 0, 0x224, 4, 0x00611bd0, 0),
    XC_C("restrict", 4, 0, 0x228, 1, 0x00000000, 0),
    XC_C("state1", 20, 0, 0x22a, 2, 0x0096bcf0, 0),
    XC_C("state2", 20, 0, 0x22c, 2, 0x0096bcf0, 0),
    XC_C("state3", 20, 0, 0x22e, 2, 0x0096bcf0, 0),
    XC_C("aitype", 4, 0, 0x230, 1, 0x00000000, 0),
    XC_C("aibonus", 3, 0, 0x232, 2, 0x00000000, 0),
    XC_C("cost mult", 2, 0, 0x234, 4, 0x00000000, 0),
    XC_C("cost add", 2, 0, 0x238, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_sounds[] = {
    XC_C("Sound", 17, 0, 0x0, 2, 0x0096bdc8, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_states[] = {
    XC_C("state", 17, 0, 0x0, 2, 0x0096bcf0, 0),
    XC_C("group", 3, 0, 0x1e, 2, 0x00000000, 0),
    XC_C("nosend", 26, 0, 0x10, 1, 0x00000000, 0),
    XC_C("hide", 26, 2, 0x10, 1, 0x00000000, 0),
    XC_C("transform", 26, 3, 0x10, 1, 0x00000000, 0),
    XC_C("aura", 26, 1, 0x10, 1, 0x00000000, 0),
    XC_C("pgsv", 26, 4, 0x10, 1, 0x00000000, 0),
    XC_C("active", 26, 5, 0x10, 1, 0x00000000, 0),
    XC_C("remhit", 26, 6, 0x10, 1, 0x00000000, 0),
    XC_C("damblue", 26, 7, 0x10, 1, 0x00000000, 0),
    XC_C("damred", 26, 8, 0x11, 1, 0x00000000, 0),
    XC_C("attblue", 26, 9, 0x11, 1, 0x00000000, 0),
    XC_C("attred", 26, 10, 0x11, 1, 0x00000000, 0),
    XC_C("curse", 26, 11, 0x11, 1, 0x00000000, 0),
    XC_C("curable", 26, 12, 0x11, 1, 0x00000000, 0),
    XC_C("plrstaydeath", 26, 13, 0x11, 1, 0x00000000, 0),
    XC_C("monstaydeath", 26, 14, 0x11, 1, 0x00000000, 0),
    XC_C("bossstaydeath", 26, 15, 0x11, 1, 0x00000000, 0),
    XC_C("disguise", 26, 16, 0x12, 1, 0x00000000, 0),
    XC_C("bossinv", 26, 37, 0x14, 1, 0x00000000, 0),
    XC_C("meleeonly", 26, 38, 0x14, 1, 0x00000000, 0),
    XC_C("restrict", 26, 17, 0x12, 1, 0x00000000, 0),
    XC_C("blue", 26, 18, 0x12, 1, 0x00000000, 0),
    XC_C("armblue", 26, 19, 0x12, 1, 0x00000000, 0),
    XC_C("rfblue", 26, 20, 0x12, 1, 0x00000000, 0),
    XC_C("rcblue", 26, 21, 0x12, 1, 0x00000000, 0),
    XC_C("rlblue", 26, 22, 0x12, 1, 0x00000000, 0),
    XC_C("rpblue", 26, 23, 0x12, 1, 0x00000000, 0),
    XC_C("stambarblue", 26, 24, 0x13, 1, 0x00000000, 0),
    XC_C("armred", 26, 25, 0x13, 1, 0x00000000, 0),
    XC_C("rfred", 26, 26, 0x13, 1, 0x00000000, 0),
    XC_C("rcred", 26, 27, 0x13, 1, 0x00000000, 0),
    XC_C("rlred", 26, 28, 0x13, 1, 0x00000000, 0),
    XC_C("rpred", 26, 29, 0x13, 1, 0x00000000, 0),
    XC_C("exp", 26, 30, 0x13, 1, 0x00000000, 0),
    XC_C("shatter", 26, 31, 0x13, 1, 0x00000000, 0),
    XC_C("life", 26, 32, 0x14, 1, 0x00000000, 0),
    XC_C("udead", 26, 33, 0x14, 1, 0x00000000, 0),
    XC_C("green", 26, 34, 0x14, 1, 0x00000000, 0),
    XC_C("nooverlays", 26, 35, 0x14, 1, 0x00000000, 0),
    XC_C("notondead", 26, 39, 0x14, 1, 0x00000000, 0),
    XC_C("noclear", 26, 36, 0x14, 1, 0x00000000, 0),
    XC_C("overlay1", 20, 0, 0x2, 2, 0x0096c7e8, 0),
    XC_C("overlay2", 20, 0, 0x4, 2, 0x0096c7e8, 0),
    XC_C("overlay3", 20, 0, 0x6, 2, 0x0096c7e8, 0),
    XC_C("overlay4", 20, 0, 0x8, 2, 0x0096c7e8, 0),
    XC_C("pgsvoverlay", 20, 0, 0xe, 2, 0x0096c7e8, 0),
    XC_C("castoverlay", 20, 0, 0xa, 2, 0x0096c7e8, 0),
    XC_C("removerlay", 20, 0, 0xc, 2, 0x0096c7e8, 0),
    XC_C("stat", 20, 0, 0x18, 2, 0x0096c800, 0),
    XC_C("setfunc", 3, 0, 0x1a, 2, 0x00000000, 0),
    XC_C("remfunc", 3, 0, 0x1c, 2, 0x00000000, 0),
    XC_C("missile", 20, 0, 0x3a, 2, 0x0096c798, 0),
    XC_C("skill", 20, 0, 0x38, 2, 0x0096bca0, 0),
    XC_C("colorpri", 4, 0, 0x20, 1, 0x00000000, 0),
    XC_C("colorshift", 4, 0, 0x21, 1, 0x00000000, 0),
    XC_C("light-r", 4, 0, 0x22, 1, 0x00000000, 0),
    XC_C("light-g", 4, 0, 0x23, 1, 0x00000000, 0),
    XC_C("light-b", 4, 0, 0x24, 1, 0x00000000, 0),
    XC_C("onsound", 20, 0, 0x26, 2, 0x0096bdc8, 0),
    XC_C("offsound", 20, 0, 0x28, 2, 0x0096bdc8, 0),
    XC_C("itemtype", 15, 0, 0x2a, 2, 0x0096c824, 0),
    XC_C("itemtrans", 13, 0, 0x2c, 1, 0x0096c5e4, 0),
    XC_C("gfxtype", 4, 0, 0x2d, 1, 0x00000000, 0),
    XC_C("gfxclass", 3, 0, 0x2e, 2, 0x00000000, 0),
    XC_C("cltevent", 20, 0, 0x30, 2, 0x0096bca8, 0),
    XC_C("clteventfunc", 3, 0, 0x32, 2, 0x00000000, 0),
    XC_C("cltactivefunc", 3, 0, 0x34, 2, 0x00000000, 0),
    XC_C("srvactivefunc", 3, 0, 0x36, 2, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_superuniques[] = {
    XC_C("Superunique", 17, 0, 0x0, 2, 0x0096c708, 0),
    XC_C("Name", 22, 0, 0x2, 2, 0x006117b0, 0),
    XC_C("Class", 19, 0, 0x4, 4, 0x0096c6ac, 0),
    XC_C("hcIdx", 2, 0, 0x8, 4, 0x00000000, 0),
    XC_C("MonSound", 19, 0, 0x18, 4, 0x0096c6b8, 0),
    XC_C("Mod1", 2, 0, 0xc, 4, 0x00000000, 0),
    XC_C("Mod2", 2, 0, 0x10, 4, 0x00000000, 0),
    XC_C("Mod3", 2, 0, 0x14, 4, 0x00000000, 0),
    XC_C("MinGrp", 2, 0, 0x1c, 4, 0x00000000, 0),
    XC_C("MaxGrp", 2, 0, 0x20, 4, 0x00000000, 0),
    XC_C("AutoPos", 4, 0, 0x24, 1, 0x00000000, 0),
    XC_C("EClass", 4, 0, 0x25, 1, 0x00000000, 0),
    XC_C("Stacks", 4, 0, 0x26, 1, 0x00000000, 0),
    XC_C("Replaceable", 4, 0, 0x27, 1, 0x00000000, 0),
    XC_C("Utrans", 4, 0, 0x28, 1, 0x00000000, 0),
    XC_C("Utrans(N)", 4, 0, 0x29, 1, 0x00000000, 0),
    XC_C("Utrans(H)", 4, 0, 0x2a, 1, 0x00000000, 0),
    XC_C("TC", 20, 0, 0x2c, 2, 0x0096c5e8, 0),
    XC_C("TC(N)", 20, 0, 0x2e, 2, 0x0096c5e8, 0),
    XC_C("TC(H)", 20, 0, 0x30, 2, 0x0096c5e8, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_uniqueappellation[] = {
    XC_C("Name", 22, 0, 0x0, 2, 0x006117b0, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_uniqueitems[] = {
    XC_C("index", 1, 31, 0x2, 32, 0x00000000, 0),
    XC_C("version", 3, 0, 0x24, 2, 0x00000000, 0),
    XC_C("enabled", 26, 0, 0x2c, 1, 0x00000000, 0),
    XC_C("ladder", 26, 3, 0x2c, 1, 0x00000000, 0),
    XC_C("code", 9, 0, 0x28, 4, 0x00000000, 0),
    XC_C("rarity", 3, 0, 0x30, 2, 0x00000000, 0),
    XC_C("lvl", 3, 0, 0x34, 2, 0x00000000, 0),
    XC_C("lvl req", 3, 0, 0x36, 2, 0x00000000, 0),
    XC_C("nolimit", 26, 1, 0x2c, 1, 0x00000000, 0),
    XC_C("carry1", 26, 2, 0x2c, 1, 0x00000000, 0),
    XC_C("chrtransform", 13, 0, 0x38, 1, 0x0096c5e4, 0),
    XC_C("invtransform", 13, 0, 0x39, 1, 0x0096c5e4, 0),
    XC_C("flippyfile", 1, 31, 0x3a, 32, 0x00000000, 0),
    XC_C("invfile", 1, 31, 0x5a, 32, 0x00000000, 0),
    XC_C("cost mult", 2, 0, 0x7c, 4, 0x00000000, 0),
    XC_C("cost add", 2, 0, 0x80, 4, 0x00000000, 0),
    XC_C("dropsound", 20, 0, 0x84, 2, 0x0096bdc8, 0),
    XC_C("dropsfxframe", 4, 0, 0x88, 1, 0x00000000, 0),
    XC_C("usesound", 20, 0, 0x86, 2, 0x0096bdc8, 0),
    XC_C("prop1", 19, 0, 0x8c, 4, 0x0096bcd8, 0),
    XC_C("par1", 25, 0, 0x90, 4, 0x006336a0, 0),
    XC_C("min1", 2, 0, 0x94, 4, 0x00000000, 0),
    XC_C("max1", 2, 0, 0x98, 4, 0x00000000, 0),
    XC_C("prop2", 19, 0, 0x9c, 4, 0x0096bcd8, 0),
    XC_C("par2", 25, 0, 0xa0, 4, 0x006336a0, 0),
    XC_C("min2", 2, 0, 0xa4, 4, 0x00000000, 0),
    XC_C("max2", 2, 0, 0xa8, 4, 0x00000000, 0),
    XC_C("prop3", 19, 0, 0xac, 4, 0x0096bcd8, 0),
    XC_C("par3", 25, 0, 0xb0, 4, 0x006336a0, 0),
    XC_C("min3", 2, 0, 0xb4, 4, 0x00000000, 0),
    XC_C("max3", 2, 0, 0xb8, 4, 0x00000000, 0),
    XC_C("prop4", 19, 0, 0xbc, 4, 0x0096bcd8, 0),
    XC_C("par4", 25, 0, 0xc0, 4, 0x006336a0, 0),
    XC_C("min4", 2, 0, 0xc4, 4, 0x00000000, 0),
    XC_C("max4", 2, 0, 0xc8, 4, 0x00000000, 0),
    XC_C("prop5", 19, 0, 0xcc, 4, 0x0096bcd8, 0),
    XC_C("par5", 25, 0, 0xd0, 4, 0x006336a0, 0),
    XC_C("min5", 2, 0, 0xd4, 4, 0x00000000, 0),
    XC_C("max5", 2, 0, 0xd8, 4, 0x00000000, 0),
    XC_C("prop6", 19, 0, 0xdc, 4, 0x0096bcd8, 0),
    XC_C("par6", 25, 0, 0xe0, 4, 0x006336a0, 0),
    XC_C("min6", 2, 0, 0xe4, 4, 0x00000000, 0),
    XC_C("max6", 2, 0, 0xe8, 4, 0x00000000, 0),
    XC_C("prop7", 19, 0, 0xec, 4, 0x0096bcd8, 0),
    XC_C("par7", 25, 0, 0xf0, 4, 0x006336a0, 0),
    XC_C("min7", 2, 0, 0xf4, 4, 0x00000000, 0),
    XC_C("max7", 2, 0, 0xf8, 4, 0x00000000, 0),
    XC_C("prop8", 19, 0, 0xfc, 4, 0x0096bcd8, 0),
    XC_C("par8", 25, 0, 0x100, 4, 0x006336a0, 0),
    XC_C("min8", 2, 0, 0x104, 4, 0x00000000, 0),
    XC_C("max8", 2, 0, 0x108, 4, 0x00000000, 0),
    XC_C("prop9", 19, 0, 0x10c, 4, 0x0096bcd8, 0),
    XC_C("par9", 25, 0, 0x110, 4, 0x006336a0, 0),
    XC_C("min9", 2, 0, 0x114, 4, 0x00000000, 0),
    XC_C("max9", 2, 0, 0x118, 4, 0x00000000, 0),
    XC_C("prop10", 19, 0, 0x11c, 4, 0x0096bcd8, 0),
    XC_C("par10", 25, 0, 0x120, 4, 0x006336a0, 0),
    XC_C("min10", 2, 0, 0x124, 4, 0x00000000, 0),
    XC_C("max10", 2, 0, 0x128, 4, 0x00000000, 0),
    XC_C("prop11", 19, 0, 0x12c, 4, 0x0096bcd8, 0),
    XC_C("par11", 25, 0, 0x130, 4, 0x006336a0, 0),
    XC_C("min11", 2, 0, 0x134, 4, 0x00000000, 0),
    XC_C("max11", 2, 0, 0x138, 4, 0x00000000, 0),
    XC_C("prop12", 19, 0, 0x13c, 4, 0x0096bcd8, 0),
    XC_C("par12", 25, 0, 0x140, 4, 0x006336a0, 0),
    XC_C("min12", 2, 0, 0x144, 4, 0x00000000, 0),
    XC_C("max12", 2, 0, 0x148, 4, 0x00000000, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_uniqueprefix[] = {
    XC_C("Name", 22, 0, 0x0, 2, 0x006117b0, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_uniquesuffix[] = {
    XC_C("Name", 22, 0, 0x0, 2, 0x006117b0, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_col k_cols_uniquetitle[] = {
    XC_C("Name", 22, 0, 0x0, 2, 0x006117b0, 0),
    { NULL, 0, 0, 0, 0, 0, 0 },
};

static const d2r_xc_schema k_schemas[] = {
    { "armor", 424, k_cols_armor },
    { "books", 32, k_cols_books },
    { "compcode", 4, k_cols_compcode },
    { "cubemain", 328, k_cols_cubemain },
    { "elemtypes", 4, k_cols_elemtypes },
    { "events", 2, k_cols_events },
    { "experience", 32, k_cols_experience },
    { "itemratio", 68, k_cols_itemratio },
    { "lvlmaze", 28, k_cols_lvlmaze },
    { "magicsuffix", 144, k_cols_magicsuffix },
    { "misscalc", 4, k_cols_misscalc },
    { "monai", 2, k_cols_monai },
    { "monequip", 28, k_cols_monequip },
    { "monlvl", 120, k_cols_monlvl },
    { "monmode", 52, k_cols_monmode },
    { "monplace", 2, k_cols_monplace },
    { "monpreset", 4, k_cols_monpreset },
    { "monseq", 6, k_cols_monseq },
    { "monstats2", 308, k_cols_monstats2 },
    { "montype", 12, k_cols_montype },
    { "overlay", 132, k_cols_overlay },
    { "properties", 46, k_cols_properties },
    { "setitems", 440, k_cols_setitems },
    { "skillcalc", 4, k_cols_skillcalc },
    { "skilldesc", 288, k_cols_skilldesc },
    { "skills", 572, k_cols_skills },
    { "sounds", 2, k_cols_sounds },
    { "states", 60, k_cols_states },
    { "superuniques", 52, k_cols_superuniques },
    { "uniqueappellation", 2, k_cols_uniqueappellation },
    { "uniqueitems", 332, k_cols_uniqueitems },
    { "uniqueprefix", 2, k_cols_uniqueprefix },
    { "uniquesuffix", 2, k_cols_uniquesuffix },
    { "uniquetitle", 2, k_cols_uniquetitle },
    /* misc and weapons compile through the SAME shared items loader
     * (0x006315d0) with the SAME 193-descriptor stack array as armor —
     * three registry entries alias one column table (exe instantiates
     * 1,628 descriptors across the 36 tables; 1,242 unique here). */
    { "misc", 424, k_cols_armor },
    { "weapons", 424, k_cols_armor },
};


int d2r_xc_schema_count(void) {
    return (int)(sizeof k_schemas / sizeof k_schemas[0]);
}

const d2r_xc_schema *d2r_xc_schema_by_index(int idx) {
    if (idx < 0 || (uint32_t)idx >= sizeof k_schemas / sizeof k_schemas[0])
        return NULL;
    return &k_schemas[idx];
}

const d2r_xc_schema *d2r_xc_schema_by_name(const char *name) {
    size_t i;
    if (name == NULL) return NULL;
    for (i = 0; i < sizeof k_schemas / sizeof k_schemas[0]; i++) {
        if (strcmp(k_schemas[i].name, name) == 0) return &k_schemas[i];
    }
    return NULL;
}
