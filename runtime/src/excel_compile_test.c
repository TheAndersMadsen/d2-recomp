/* excel_compile_test.c — THE ACCEPTANCE + units for the schema-driven
 * excel .txt → .bin compiler (d2r/excel_compile.h).
 *
 * Acceptance (docs/fleet/D2COMMON_SCHEMA.md adoption plan): for every
 * table with a real reference payload, parse the source .txt rows (census
 * extract conventions: line 1 = header names, tab-separated, CRLF, the
 * LoD marker row's first cell is exactly "Expansion"), compile through
 * d2r_xc_compile with the transcribed schema and the recovered linker
 * wiring, and memcmp against the 36 real 1.14b reference payloads.
 * Bit-exact, or the verdict names the table and the first differing
 * record/offset/column.
 *
 * Reference data (gitignored, read at runtime, never embedded):
 *   build/glm2-txt-bin/run-001/bins/            reference payloads
 *   build/glm2-txt-census/run-001/extract/      source tables
 *   build/glm2-txtbin/ref/colors.txt            colors.txt (d2exp)
 *   build/glm2-txtbin/ref/lng/patch114b.tbl     1.14b patch string tbl
 *   build/glm2-txtbin/ref/lng/expansionstring.tbl, string.tbl
 * Missing data => the acceptance tier SKIPs, and the authored units that
 * resolve NAMES through the census-built pools (skills/skillcalc/
 * itemstatcost/events) SKIP too — with the pools empty they would fail
 * spuriously instead of proving anything. Fixture-only units always run.
 * Emitted payloads are written to build/glm2-txtbin/acceptance-run/.
 *
 * Recovered wiring verified byte-exact against the reference bins (full
 * rationale in docs/fleet/EXCEL_COMPILE.md):
 *   - u32 record count, then count × stride records
 *   - "Expansion" marker rows are compiled out (all 11 rows-1 tables)
 *   - registration pools: distinct-name index, first occurrence wins,
 *     "" registers (montype row 0 holds the empty name at index 0);
 *     itemtypes / monmode / skills-client / monstats2 pools are
 *     per-row overwrite instead
 *   - code/string compares are case-insensitive and right-trimmed
 *   - per-linker miss defaults: 0-class (elemtypes, monequip loc,
 *     itemtypes, monsounds, treasureclass, montype equiv, sounds, sets)
 *     vs all-ones class (everything else)
 *   - treasure classes: treasureclassex row index + 161 (189/189 pairs)
 *   - type 22: patch(+10000) -> expansion(+20000) -> base string-tbl
 *     index via the W47 signed-byte ELF hash probe; empty and missing
 *     keys collapse to the engine's empty-string entry 5382
 *   - type 23 monpreset 0x00659990: superunique(2)/monplace(0)/
 *     monstats(1) kind byte at 0x1 + index u16 at 0x2
 *   - type 23 monstats2 0x00657010: per-selector count at 0x15+k plus
 *     12 compcode-index bytes at 0x26+12k, unfilled = 0xFF; empty or
 *     >4-char comma tokens end the scan UNCOUNTED; selector 15 (S8v)
 *     with a present cell also writes the 0x25 aggregate byte =
 *     sum of (count-1) over the 16 selector counts with count > 1,
 *     clamped to 0xFE (FUN_00657010 tail; closed by the
 *     monstats2-aggregate lane, cross-checked in
 *     tests/glm_wave2/excel_monstats2_test.py)
 *   - type 23 cubemain 0x00669080 inputs (FUN_00668600): u16 flags at +0
 *     (1 items / 2 itemtypes index, 4 nos, 8 sock, 0x10 eth, 0x20 noe,
 *     0x40 unique/set by name, 0x80 upg, 0x100 bas, 0x200 exc, 0x400 eli,
 *     0x800 nru), u16 index at +2 (0xFFFF for "any"), u16 set/unique
 *     pool id = row+1 at +4, u8 quality at +6 (1 low 2 nor 3 hiq 4 mag
 *     5 set 6 rar 7 uni 8 crf 9 tmp), u8 qty at +7; resolution order
 *     any -> itemtypes -> items -> unique -> set, pool lookups gated on
 *     head length < 5; unknown tag stops the scan
 *   - type 23 cubemain 0x006690B0 outputs (FUN_00668a90): u16 flags at +0
 *     (1 mod, 2 sock, 4 eth, 0x10 uns, 0x20 rem, 0x40 reg, 0x80 exc,
 *     0x100 eli, 0x200 rep, 0x400 rch, |8 for set/unique outputs), u16
 *     items/itemtypes index at +2 (items FIRST here, then itemtypes),
 *     u16 set/unique pool id = row+1 at +4, u8 quality at +6, u8 qty at
 *     +7 (qty=N or sock=N), u8 kind at +8 (0xFC items code / 0xFD
 *     itemtypes code / 0xFE useitem / 0xFF usetype|reg / 1..3 the Cow,
 *     Pandemonium and Pandemonium Finale portals), pre=/suf= u16 lists
 *     packing from +0xc / +0x12, set/unique outputs carry the row lvl
 *     byte at +0xb
 *   - type 25 formula columns (0x611BD0 skills cache, 0x611C70 skilldesc
 *     cache, 0x631530 items cache): the cell compiles to RPN bytecode
 *     (FUN_006c1ae0 shunting-yard: precedence DAT_006fc874, arity
 *     FUN_006c1820, const/name emitters FUN_006c19c0/0x006c1a50) and the
 *     u32 is the pre-append size of the table's bytecode cache
 *     (FUN_006118b0, reset per table — reference offsets start at 0);
 *     expressions without names/functions fold to a single constant
 *     (FUN_006c0bc0 evaluator, signed IDIV with /0 -> 0). Names resolve
 *     through FUN_006119f0 (skills path) / FUN_006314a0 (items path):
 *     skill()/sklvl() args hit the skills pool (NUMBER = row id),
 *     miss() the missiles pool, stat() itemstatcost ("base" 1, "mod" 2),
 *     everything else fourccs into the skillcalc pool (NAME = row index);
 *     the tokenizer's '.field' sub-paths are always NUMBER tokens; the
 *     function tables are min/max/accr[/skill/miss/stat/sklvl] with
 *     sklvl arity 3, everything else 2. Empty/failed cells = 0xFFFFFFFF
 *     (no cache growth)
 *   - type 25 params (0x6336A0): numeric cells parse; empty = 0;
 *     non-numeric params resolve via the skills pool
 *
 * All 36 tables with a recovered schema are bit-exact against their
 * reference payloads. The last two residuals were CLOSED by the
 * microdigs lane — both were the SAME recovered parse rule (the exe's
 * decimal "fold" conversion, FUN_006bd780 numeric case 0x006bde15..0x
 * 0x006bde31: acc = acc*10 + (signed char)c - '0' over EVERY byte up
 * to the NUL — no whitespace skip, no digit filter, no '+' — with a
 * single leading '-' negating the whole fold, 0x006bde39/0x006bde3e;
 * write dispatch 0x006bde4f/0x006bde56 through the jump table at
 * 0x006be0f4/index 0x006be10c: types 2/8 int 0x006bde5d, 3 word
 * 0x006bdeed, 4/6 byte 0x006bde06, 5 conditional byte 0x006bde64,
 * 26 bit set/clear 0x006bde7c via 0x00410b10/0x00410b50 with the mask
 * tables 0x006ce268/0x006ce2e8):
 *   misc rec45-47 TMogMin/TMogMax ' ' cells (6 bytes): ' ' folds to
 *   -16, stored as (char)-16 = 0xF0 = 240
 *   skills rec159 (MaggotEgg) byte 0x8 = 0x10: 'scroll' (type 26,
 *   aux 36 -> bit 4 of byte 0x8) holds ' ', folds to -16 != 0, so the
 *   SET helper fires — the 'warp' column itself was never involved
 * The fold census over all 36 tables (279,724 numeric-bound cells,
 * tests/glm_wave2/excel_microdigs_test.py) proves these seven cells
 * are the ONLY ones the fold rule reads differently from an
 * atol-style scan. The production writer now carries the fold parse
 * (excel_compile.c xc_fold — adopted from the x_fold model below by
 * the excel-production-closure lane), so the acceptance compiles the
 * REGISTRY schemas directly: the microdigs rebind copies and their
 * model callbacks are RETIRED (x_fold and the fixtures below stay as
 * the unit-level pin of the recovered parse).
 * monstats2's 0x25 aggregate byte is CLOSED (FUN_00657010 tail:
 * sum of count-1 over the 16 selector counts, clamp 0xFE). cubemain is
 * CLOSED (input+output grammar recovered from FUN_00668600/FUN_00668a90,
 * 151/151 records exact) and the formula bytecode is CLOSED (misc,
 * skills, skilldesc; independent Python cross-check in
 * tests/glm_wave2/excel_formula_bytecode_test.py).
 */
#include "d2r/excel_compile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks, g_fails;
static int g_skips;
static int g_pool_loads_missing;
/* 1 iff every census-extract table and all three lng .tbl files loaded
 * (see pools_build/tbls_load). Only then do name-resolution checks prove
 * anything; unstaged evidence must skip, not fail. */
static int g_units_ref_ok;

static void unit_ref_skip(const char *what) {
    g_skips++;
    printf("SKIP %s (reference txt/tbl data not staged under build/ — "
           "same pruned-evidence class as the acceptance tier)\n", what);
}

#define CHECK(cond, ...) do {                                           \
        g_checks++;                                                     \
        if (!(cond)) {                                                  \
            g_fails++;                                                  \
            printf("FAIL %s:%d: ", __func__, __LINE__);                 \
            printf(__VA_ARGS__);                                        \
            printf("\n");                                               \
        }                                                               \
    } while (0)

#ifndef XC_REPO
#define XC_REPO "."
#endif
#define TXT_DIR    XC_REPO "/build/glm2-txt-census/run-001/extract"
#define BINS_DIR   XC_REPO "/build/glm2-txt-bin/run-001/bins"
#define OUT_DIR    XC_REPO "/build/glm2-txtbin/acceptance-run"
#define COLORS_TXT XC_REPO "/build/glm2-txtbin/ref/colors.txt"
#define LNG_DIR    XC_REPO "/build/glm2-txtbin/ref/lng"

/* ------------------------------------------------------------------ *
 * TSV loader (census conventions), single pass
 * ------------------------------------------------------------------ */
typedef struct xtsv {
    char *buf;
    char **cells;        /* every cell of the file, in order */
    char **hdr;          /* = cells[0 .. nhdr)               */
    uint16_t nhdr;
    char ***rows;        /* rows[r] = &cells[off]            */
    uint16_t *row_off;
    uint16_t *row_ncells;
    uint32_t nrows;
} xtsv;

static int xt_load(xtsv *t, const char *table) {
    char path[512];
    FILE *f;
    long sz;
    size_t i, n, cap;
    uint32_t nlines = 1, line = 0;
    uint16_t w = 0;
    size_t nc = 0;
    char *cellstart;

    memset(t, 0, sizeof *t);
    snprintf(path, sizeof path, TXT_DIR "/data__global__excel__%s.txt",
             table);
    f = fopen(path, "rb");
    if (f == NULL) return -1;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    t->buf = (char *)malloc((size_t)sz + 1);
    if (t->buf == NULL) { fclose(f); return -1; }
    n = fread(t->buf, 1, (size_t)sz, f);
    fclose(f);
    t->buf[n] = '\0';

    { /* compact CRLF -> LF in place */
        size_t r, wr = 0;
        for (r = 0; r < n; r++) {
            if (t->buf[r] == '\r' && r + 1 < n && t->buf[r + 1] == '\n')
                continue;
            t->buf[wr++] = t->buf[r];
        }
        n = wr;
        t->buf[n] = '\0';
    }
    for (i = 0; i < n; i++) {
        if (t->buf[i] == '\n') nlines++;
    }
    cap = 4;
    for (i = 0; i < n; i++) {
        if (t->buf[i] == '\t' || t->buf[i] == '\n') cap++;
    }
    cap += 4;
    t->cells = (char **)malloc(cap * sizeof *t->cells);
    t->rows = (char ***)calloc(nlines, sizeof *t->rows);
    t->row_off = (uint16_t *)calloc(nlines, sizeof *t->row_off);
    t->row_ncells = (uint16_t *)calloc(nlines, sizeof *t->row_ncells);
    if (t->cells == NULL || t->rows == NULL || t->row_off == NULL ||
        t->row_ncells == NULL)
        return -1;

    cellstart = t->buf;
    for (i = 0; i <= n; i++) {
        int eol = (i == n) || (t->buf[i] == '\n');
        if (eol && cellstart == t->buf + i && w == 0)
            break; /* trailing newline: no phantom row */
        if (t->buf[i] == '\t' || eol) {
            t->buf[i] = '\0';
            t->cells[nc++] = cellstart;
            cellstart = t->buf + i + 1;
            w++;
            if (eol) {
                if (line == 0) {
                    t->hdr = t->cells;
                    t->nhdr = w;
                } else {
                    t->rows[line - 1] = t->cells + (nc - w);
                    t->row_off[line - 1] = (uint16_t)(nc - w);
                    t->row_ncells[line - 1] = w;
                    t->nrows = line;
                }
                line++;
                w = 0;
            }
        }
    }
    return t->hdr != NULL ? 0 : -1;
}

static void xt_free(xtsv *t) {
    free(t->buf);
    free(t->cells);
    free(t->rows);
    free(t->row_off);
    free(t->row_ncells);
    memset(t, 0, sizeof *t);
}

static uint16_t xt_col(const xtsv *t, const char *name) {
    uint16_t i;
    for (i = 0; i < t->nhdr; i++) {
        const char *a = t->hdr[i], *b = name;
        while (*a != '\0' && *b != '\0') {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
            if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
            if (ca != cb) break;
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0') return i;
    }
    return 0xFFFFu;
}

/* ------------------------------------------------------------------ *
 * Linker pools
 * ------------------------------------------------------------------ */
#define XKEYLEN 48

typedef struct {
    uint32_t link;
    int mode;            /* 0 = distinct first-wins, 1 = per-row overwrite */
    uint32_t miss;
    uint32_t n, cap;
    char (*keys)[XKEYLEN];
    uint32_t *vals;
} xpool;

#define XPOOL(link_, mode_, miss_, cap_) \
    { link_, mode_, miss_, 0, cap_, NULL, NULL }

static xpool g_pools[] = {
    XPOOL(0x96BCB0u, 0, 0xFFFFFFFFu, 128),  /* compcode   */
    XPOOL(0x96BC4Cu, 0, 0u,          32),   /* elemtypes  */
    XPOOL(0x96BC6Cu, 0, 0xFFFFFFFFu, 96),   /* skillcalc  */
    XPOOL(0x96BC8Cu, 0, 0xFFFFFFFFu, 64),   /* misscalc   */
    XPOOL(0x96BCA8u, 0, 0xFFFFFFFFu, 32),   /* events     */
    XPOOL(0x96BCBCu, 0, 0xFFFFFFFFu, 192),  /* monai      */
    XPOOL(0x96BCD8u, 0, 0xFFFFFFFFu, 400),  /* properties */
    XPOOL(0x96BCF0u, 0, 0xFFFFFFFFu, 256),  /* states     */
    XPOOL(0x96BDC8u, 0, 0u,          4800), /* sounds     */
    XPOOL(0x96C6D0u, 0, 0xFFFFFFFFu, 64),   /* monplace   */
    XPOOL(0x96C708u, 0, 0xFFFFFFFFu, 96),   /* superuniques */
    XPOOL(0x96C7ACu, 0, 0xFFFFFFFFu, 128),  /* monseq     */
    XPOOL(0x96C7C0u, 0, 0xFFFFFFFFu, 256),  /* skilldesc  */
    XPOOL(0x96C7CCu, 0, 0xFFFFFFFFu, 400),  /* skills     */
    XPOOL(0x96C7E8u, 0, 0xFFFFFFFFu, 384),  /* overlay    */
    XPOOL(0x96C824u, 1, 0u,          128),  /* itemtypes  */
    XPOOL(0x96C838u, 0, 0u,          48),   /* sets       */
    XPOOL(0x96C868u, 0, 0u,          64),   /* montype    */
    XPOOL(0x96C6ACu, 0, 0xFFFFFFFFu, 800),  /* monstats   */
    XPOOL(0x96C6B8u, 0, 0u,          256),  /* monsounds  */
    XPOOL(0x96C798u, 0, 0xFFFFFFFFu, 1024), /* missiles */
    XPOOL(0x96C800u, 0, 0xFFFFFFFFu, 512),  /* itemstatcost */
    XPOOL(0x96C81Cu, 0, 0xFFFFFFFFu, 32),   /* pettype    */
    XPOOL(0x96BC5Cu, 1, 0xFFu,       24),   /* monmode tokens */
    XPOOL(0x96BC34u, 0, 0xFFu,       8),    /* charclass (exe) */
    XPOOL(0x96BC64u, 0, 0xFFu,       24),   /* seq names (plrmode/exe) */
    XPOOL(0x96BC3Cu, 0, 0u,          16),   /* body loc (exe) */
    XPOOL(0x96BC54u, 0, 0xFFu,       16),   /* hit class (exe) */
    XPOOL(0x96C5E4u, 0, 0xFFu,       32),   /* colors     */
    XPOOL(0x96C6C4u, 1, 0xFFFFu,     700),  /* monstats2 Id (per-row) */
    XPOOL(0x96BCA0u, 1, 0xFFFFu,     400),  /* skills (client, per-row) */
    XPOOL(0x96000001u, 0, 0xFFu,     8),    /* skills range (exe slot) */
    XPOOL(0x96C850u, 0, 0xFFFFFFFFu, 512),  /* uniqueitems names (cubemain) */
    XPOOL(0x96C844u, 0, 0xFFFFFFFFu, 192),  /* setitems names (cubemain) */
    XPOOL(0u,        0, 0xFFFFFFFFu, 768),  /* items (weapons+armor+misc) */
};
#define NPOOLS (sizeof g_pools / sizeof g_pools[0])

static void xlc(char *dst, size_t capacity, const char *s) {
    size_t n;
    size_t i;
    if (s == NULL) s = "";
    n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
    if (n >= capacity) n = capacity - 1;
    memcpy(dst, s, n);
    dst[n] = '\0';
    for (i = 0; i < n; i++) {
        if (dst[i] >= 'A' && dst[i] <= 'Z') dst[i] = (char)(dst[i] + 32);
    }
}

static xpool *xp_find(uint32_t link) {
    size_t i;
    for (i = 0; i < NPOOLS; i++) {
        if (g_pools[i].link == link && g_pools[i].cap > 0)
            return &g_pools[i];
    }
    return NULL;
}

static void xp_put(xpool *p, const char *key, uint32_t val, int mode) {
    char lk[XKEYLEN];
    uint32_t i;
    xlc(lk, sizeof lk, key);
    for (i = 0; i < p->n; i++) {
        if (strcmp(p->keys[i], lk) == 0) {
            if (mode == 1) p->vals[i] = val;
            return; /* first occurrence wins */
        }
    }
    if (p->n >= p->cap) return;
    memcpy(p->keys[p->n], lk, XKEYLEN);
    p->vals[p->n] = val;
    p->n++;
}

static int xp_get(const xpool *p, const char *key, uint32_t *out) {
    char lk[XKEYLEN];
    uint32_t i;
    xlc(lk, sizeof lk, key);
    for (i = 0; i < p->n; i++) {
        if (strcmp(p->keys[i], lk) == 0) {
            *out = p->vals[i];
            return 1;
        }
    }
    return 0;
}

static void pools_alloc(void) {
    size_t i;
    for (i = 0; i < NPOOLS; i++) {
        g_pools[i].keys =
            (char (*)[XKEYLEN])calloc(g_pools[i].cap, XKEYLEN);
        g_pools[i].vals = (uint32_t *)calloc(g_pools[i].cap, 4);
    }
}

static void pools_free(void) {
    size_t i;
    for (i = 0; i < NPOOLS; i++) {
        free(g_pools[i].keys);
        free(g_pools[i].vals);
        g_pools[i].keys = NULL;
        g_pools[i].vals = NULL;
    }
}

static void pools_init_fixed(void) {
    static const char *cc[] = { "ama", "sor", "nec", "pal", "bar", "dru",
                                "ass" };
    static const char *sq[] = { "DT", "NU", "WL", "RN", "GH", "TN", "TW",
                                "A1", "A2", "BL", "SC", "TH", "KK", "S1",
                                "S2", "S3", "S4", "DD", "SQ" };
    static const char *bl[] = { "head", "neck", "tors", "rarm", "larm",
                                "rrin", "lrin", "belt", "feet", "glov" };
    static const char *hc[] = { "hth", "1hss", "1hsl", "2hss", "2hsl",
                                "1ht", "2ht", "club", "staf", "bow",
                                "xbow" };
    static const char *rv[] = { "none", "h2h", "rng", "both" };
    xpool *p;
    size_t i;
    p = xp_find(0x96BC34u);
    for (i = 0; p != NULL && i < sizeof cc / sizeof cc[0]; i++)
        xp_put(p, cc[i], (uint32_t)i, 0);
    p = xp_find(0x96BC64u);
    for (i = 0; p != NULL && i < sizeof sq / sizeof sq[0]; i++)
        xp_put(p, sq[i], (uint32_t)i, 0);
    p = xp_find(0x96BC3Cu);
    for (i = 0; p != NULL && i < sizeof bl / sizeof bl[0]; i++)
        xp_put(p, bl[i], (uint32_t)i + 1, 0);
    p = xp_find(0x96BC54u);
    for (i = 0; p != NULL && i < sizeof hc / sizeof hc[0]; i++)
        xp_put(p, hc[i], (uint32_t)i + 1, 0);
    p = xp_find(0x96000001u);
    for (i = 0; p != NULL && i < 4; i++) xp_put(p, rv[i], (uint32_t)i, 0);
}

static const struct { uint32_t link; const char *txt; const char *col; }
POOL_SRC[] = {
    { 0x96BCB0u, "compcode",     "code" },
    { 0x96BC4Cu, "elemtypes",    "code" },
    { 0x96BC6Cu, "skillcalc",    "code" },
    { 0x96BC8Cu, "misscalc",     "code" },
    { 0x96BCA8u, "events",       "event" },
    { 0x96BCBCu, "monai",        "AI" },
    { 0x96BCD8u, "properties",   "code" },
    { 0x96BCF0u, "states",       "state" },
    { 0x96BDC8u, "sounds",       "Sound" },
    { 0x96C6D0u, "monplace",     "code" },
    { 0x96C708u, "superuniques", "Superunique" },
    { 0x96C7ACu, "monseq",       "sequence" },
    { 0x96C7C0u, "skilldesc",    "skilldesc" },
    { 0x96C7CCu, "skills",       "skill" },
    { 0x96C7E8u, "overlay",      "overlay" },
    { 0x96C824u, "itemtypes",    "Code" },
    { 0x96C838u, "sets",         "name" },
    { 0x96C868u, "montype",      "type" },
    { 0x96C6ACu, "monstats",     "Id" },
    { 0x96C6B8u, "monsounds",    "Id" },
    { 0x96C798u, "missiles",     "Missile" },
    { 0x96C800u, "itemstatcost", "Stat" },
    { 0x96C81Cu, "pettype",      "pet type" },
    { 0x96BC5Cu, "monmode",      "token" },
    { 0x96C6C4u, "monstats2",    "Id" },
    { 0x96BCA0u, "skills",       "skill" },
};

static xtsv g_tcx;
static int g_tcx_ok;
static xtsv g_uniq, g_sets;
static int g_uniq_ok, g_sets_ok;

/* Register `col` of every row of `t` (marker rows included) in the pool
 * `link`, value = 0-based row index (cubemain set/unique names). */
static void xp_name_pool(uint32_t link, const xtsv *t, const char *col) {
    xpool *p = xp_find(link);
    uint16_t ci;
    uint32_t r;
    if (p == NULL || t == NULL || t->buf == NULL) return;
    ci = xt_col(t, col);
    if (ci == 0xFFFFu) return;
    for (r = 0; r < t->nrows; r++) {
        const char *cell = (ci < t->row_ncells[r]) ? t->rows[r][ci] : "";
        xp_put(p, cell, r, 0);
    }
}

/* Cell (row, ci) of a loaded table, "" when absent. */
static const char *xt_cell(const xtsv *t, uint32_t row, uint16_t ci) {
    if (t == NULL || row >= t->nrows) return "";
    return (ci < t->row_ncells[row]) ? t->rows[row][ci] : "";
}

static void pools_build(void) {
    size_t k;
    int loads_missing = 0;
    pools_init_fixed();
    for (k = 0; k < sizeof POOL_SRC / sizeof POOL_SRC[0]; k++) {
        xpool *p = xp_find(POOL_SRC[k].link);
        xtsv t;
        uint16_t ci;
        uint32_t i;
        if (p == NULL || xt_load(&t, POOL_SRC[k].txt) != 0) {
            loads_missing++;
            continue;
        }
        ci = xt_col(&t, POOL_SRC[k].col);
        if (ci != 0xFFFFu) {
            i = 0;
            for (uint32_t r = 0; r < t.nrows; r++) {
                const char *first = t.rows[r][0];
                const char *cell =
                    (ci < t.row_ncells[r]) ? t.rows[r][ci] : "";
                /* the LoD marker is the FIRST cell, whatever column the
                 * pool key lives in (itemtypes 'Code' is column 1) */
                if (first != NULL && strcmp(first, "Expansion") == 0)
                    continue;
                xp_put(p, cell, (p->mode == 1) ? i : p->n, p->mode);
                i++;
            }
        }
        xt_free(&t);
    }
    { /* combined items pool: weapons, then armor, then misc codes */
        static const char *tabs[] = { "weapons", "armor", "misc" };
        xpool *p = xp_find(0u);
        size_t ti;
        for (ti = 0; p != NULL && ti < 3; ti++) {
            xtsv t;
            uint16_t ci;
            if (xt_load(&t, tabs[ti]) != 0) {
                loads_missing++;
                continue;
            }
            ci = xt_col(&t, "code");
            if (ci != 0xFFFFu) {
                for (uint32_t r = 0; r < t.nrows; r++) {
                    const char *first = t.rows[r][0];
                    const char *cell =
                        (ci < t.row_ncells[r]) ? t.rows[r][ci] : "";
                    if (first != NULL && strcmp(first, "Expansion") == 0)
                        continue;
                    xp_put(p, cell, p->n, 0);
                }
            }
            xt_free(&t);
        }
    }
    { /* colors.txt (extracted from d2exp; codes in row order) */
        FILE *f = fopen(COLORS_TXT, "rb");
        if (f != NULL) {
            static char buf[4096];
            xpool *p = xp_find(0x96C5E4u);
            uint32_t idx = 0;
            char *q;
            size_t got = fread(buf, 1, sizeof buf - 1, f);
            fclose(f);
            buf[got] = '\0';
            q = buf;
            while (q != NULL && *q != '\0') {
                char *nl = strchr(q, '\n');
                char *tab = strchr(q, '\t');
                if (tab != NULL) {
                    char *code = tab + 1;
                    char *cr = strchr(code, '\r');
                    if (nl != NULL && cr > nl) cr = NULL;
                    if (cr != NULL) *cr = '\0';
                    if (nl != NULL) *nl = '\0';
                    if (idx > 0 && p != NULL) xp_put(p, code, idx - 1, 0);
                    idx++;
                }
                if (nl == NULL) break;
                q = nl + 1;
            }
        }
    }
    g_tcx_ok = (xt_load(&g_tcx, "treasureclassex") == 0);
    /* cubemain set/unique name pools (DAT_0096C850 uniqueitems /
     * DAT_0096C844 setitems): the exe's registration pass runs BEFORE the
     * marker-row filter, so pool ids count every txt row (0-based here;
     * the callbacks write id+1 — 1-based, 0 = none). The tables stay
     * loaded: the callbacks also need each row's base-item code + lvl. */
    g_uniq_ok = (xt_load(&g_uniq, "uniqueitems") == 0);
    g_sets_ok = (xt_load(&g_sets, "setitems") == 0);
    if (g_uniq_ok) xp_name_pool(0x96C850u, &g_uniq, "index");
    if (g_sets_ok) xp_name_pool(0x96C844u, &g_sets, "index");
    g_pool_loads_missing = loads_missing;
}

/* ------------------------------------------------------------------ *
 * String tables (type 22): W47 ELF-hash probe
 * ------------------------------------------------------------------ */
typedef struct { char *data; size_t len; } xtbl;
static xtbl g_tbls[3];
static const uint32_t g_tbl_base[3] = { 10000u, 20000u, 0u };
static int g_tbls_n;
#define XSTR_EMPTY 5382u

static uint32_t x_elf_hash(const char *s) {
    uint32_t h = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p != 0) {
        signed char b = (signed char)*p;
        uint32_t g;
        h = (h * 16u + (uint32_t)(long long)b) & 0xFFFFFFFFu;
        g = h & 0xF0000000u;
        if (g != 0) {
            h ^= (g >> 24);
            h &= 0x0FFFFFFFu;
        }
        p++;
    }
    return h;
}

static int x_tbl_probe(const xtbl *t, const char *key, uint32_t *out) {
    uint16_t nodes, slot;
    uint32_t hash_size, tries, base, i;
    if (t->data == NULL || t->len < 21) return 0;
    memcpy(&nodes, t->data + 2, 2);
    memcpy(&hash_size, t->data + 4, 4);
    memcpy(&tries, t->data + 13, 4);
    if (hash_size == 0) return 0;
    base = 21 + 2u * (uint32_t)nodes;
    slot = (uint16_t)(x_elf_hash(key) % hash_size);
    for (i = 0; i < tries && i < hash_size; i++) {
        const uint8_t *node = (const uint8_t *)t->data + base +
                              (size_t)slot * 17u;
        uint32_t key_off;
        uint16_t idx;
        if (node[0] == 1) {
            memcpy(&idx, node + 1, 2);
            memcpy(&key_off, node + 7, 4);
            if (key_off < t->len &&
                    strcmp(t->data + key_off, key) == 0) {
                *out = idx;
                return 1;
            }
        }
        slot = (uint16_t)((slot + 1u) % (uint16_t)hash_size);
    }
    return 0;
}

static void tbls_load(void) {
    static const char *names[] = { "patch114b.tbl", "expansionstring.tbl",
                                   "string.tbl" };
    size_t i;
    for (i = 0; i < 3; i++) {
        char path[512];
        FILE *f;
        long sz;
        snprintf(path, sizeof path, LNG_DIR "/%s", names[i]);
        f = fopen(path, "rb");
        if (f == NULL) continue;
        if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 ||
            fseek(f, 0, SEEK_SET) != 0) {
            fclose(f);
            continue;
        }
        g_tbls[g_tbls_n].data = (char *)malloc((size_t)sz);
        if (g_tbls[g_tbls_n].data != NULL &&
            fread(g_tbls[g_tbls_n].data, 1, (size_t)sz, f) == (size_t)sz) {
            g_tbls[g_tbls_n].len = (size_t)sz;
            g_tbls_n++;
        } else {
            free(g_tbls[g_tbls_n].data);
        }
        fclose(f);
    }
}

static void tbls_free(void) {
    int i;
    for (i = 0; i < g_tbls_n; i++) free(g_tbls[i].data);
    g_tbls_n = 0;
}

/* ------------------------------------------------------------------ *
 * Formula bytecode compiler (Game.exe 1.14d FUN_006c1ae0 family)
 *
 * Ground truth: tokenizer FUN_006c11c0, compile driver FUN_006c1ae0
 * (shunting-yard over opstack state: op bytes with precedence table
 * DAT_006fc874, parallel value stack, balance counter = operand stack
 * discipline), shunt FUN_006c18a0, arity FUN_006c1820, const/name
 * emitters FUN_006c19c0/FUN_006c1a50, fold evaluator FUN_006c0bc0,
 * function resolvers LAB_00611930 (skills: min/max/accr/skill/miss/
 * stat/sklvl) and LAB_00631430 (items: min/max/accr/stat), name
 * resolvers FUN_006119f0 / FUN_006314a0, pool probes FUN_006bd3c0
 * (string tree) and FUN_006bd130 (fourcc binary search). The record
 * u32 is the bytecode cache's pre-append size (FUN_006118b0); caches
 * restart at 0 per table (all three reference tables start at 0).
 * ------------------------------------------------------------------ */
#define XFC_CAP   0x400u /* the exe's 1024-byte scratch buffer */
#define XFC_MAXOP 0x40u  /* operator stack capacity (state+0x140 cap) */

/* bytecode ops (values are the executor's: 0xa='<', 0xb='>',
 * 0xc='<=', 0xd='>='; the comparison tokens map across, per
 * FUN_006c1ae0's switch: '<'->0xa, '>'->0xb, '<='->0xc, '>='->0xd) */
#define XB_FUNC 0x01
#define XB_SENT 0x02
#define XB_LT   0x0a
#define XB_GT   0x0b
#define XB_LE   0x0c
#define XB_GE   0x0d
#define XB_EQ   0x0e
#define XB_NE   0x0f
#define XB_ADD  0x10
#define XB_SUB  0x11
#define XB_MUL  0x12
#define XB_DIV  0x13
#define XB_POW  0x14
#define XB_NEG  0x15
#define XB_TERN 0x16
#define XB_COLON 0x17

/* tokenizer tokens (exe numbering) */
#define XT_LP 0
#define XT_RP 1
#define XT_COMMA 2
#define XT_PLUS 3
#define XT_MINUS 4
#define XT_MUL 5
#define XT_DIV 6
#define XT_Q 7
#define XT_COLON 8
#define XT_POW 9
#define XT_LE 0x0a
#define XT_LT 0x0b
#define XT_GT 0x0c
#define XT_GE 0x0d
#define XT_EQ 0x0e
#define XT_NE 0x0f
#define XT_NUM 0x10
#define XT_NAME 0x11
#define XT_FUNC 0x12

/* precedence by bytecode op (DAT_006fc874, first 0x18 entries) */
static const uint8_t xf_prec[0x18] = {
    0x17, 0x01, 0x02, 0x03, 0x09, 0x09, 0x09, 0x09,
    0x09, 0x09, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f,
    0x11, 0x11, 0x13, 0x13, 0x14, 0x15, 0x16, 0x00
};

typedef struct {
    uint8_t  op[XFC_MAXOP];   /* operator stack (top = op[depth-1])    */
    uint32_t val[XFC_MAXOP];  /* parallel value stack                  */
    int      depth;
    int32_t  bal;             /* operand-balance counter (state+0x144) */
} xfst;

static int xf_isspace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' ||
           c == '\f' || c == '\r';
}

static int xf_isdigit(char c) { return c >= '0' && c <= '9'; }
static int xf_isalpha(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
static int xf_isalnum(char c) { return xf_isalpha(c) || xf_isdigit(c); }

/* true if the cell lexes any identifier (so its compile result depends on
 * the census-built name pools, unlike pure-numeric cells) */
static int xf_hasident(const char *s) {
    for (; *s != '\0'; s++)
        if (xf_isalpha(*s) || *s == '\'' || *s == '(') return 1;
    return 0;
}

static int xf_eq(const char *a, const char *b) { /* both lowercase */
    while (*a != '\0' && *b != '\0') {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

/* fourcc key: first 4 chars of the lowercased name, space-padded. The
 * pools store xlc()'d keys, so this is the exe's u32 lookup as a string
 * compare (all skillcalc/misscalc codes are <= 4 chars, no spaces). */
static void xf_fourcc(const char *name, char *out /* >= 5 */) {
    char lk[XKEYLEN];
    size_t i, n;
    xlc(lk, sizeof lk, name);
    n = strlen(lk);
    if (n > 4) n = 4;
    for (i = 0; i < 4; i++)
        out[i] = (i < n) ? lk[i] : ' ';
    out[4] = '\0';
}

/* function tables: name (lowercase) -> id, or -1 */
static int xf_funcid(const char *name, int itemspath) {
    char lk[XKEYLEN];
    xlc(lk, sizeof lk, name);
    if (xf_eq(lk, "min")) return 0;
    if (xf_eq(lk, "max")) return 1;
    if (xf_eq(lk, "accr")) return 2;
    if (itemspath) {
        if (xf_eq(lk, "stat")) return 3;   /* LAB_00631430 */
        return -1;
    }
    if (xf_eq(lk, "skill")) return 3;      /* LAB_00611930 */
    if (xf_eq(lk, "miss")) return 4;
    if (xf_eq(lk, "stat")) return 5;
    if (xf_eq(lk, "sklvl")) return 6;
    return -1;
}

/* name resolver: FUN_006119f0 (skills) / FUN_006314a0 (items).
 * Returns 1 -> NUMBER token (pool-hit flag != 0), 0 -> NAME token
 * (flag == 0), -1 -> unresolved (exe compiles the name as constant 0). */
static int xf_resolve(const char *name, int mode, uint32_t extra,
                      int itemspath, uint32_t *val) {
    char lk[XKEYLEN], k4[8];
    xpool *p;
    uint32_t v;
    xlc(lk, sizeof lk, name);
    if (mode == 1) {
        if (itemspath) {
            if (extra == 3u) {             /* stat( — items resolver */
                p = xp_find(0x96C800u);
                if (p != NULL && xp_get(p, lk, &v)) { *val = v; return 1; }
                if (xf_eq(lk, "base")) { *val = 1; return 0; }
                if (xf_eq(lk, "mod")) { *val = 2; return 0; }
                *val = 0;
                return 0;
            }
        } else {
            if (extra == 3u || extra == 6u) {    /* skill( / sklvl( */
                p = xp_find(0x96C7CCu);
                if (p != NULL && xp_get(p, lk, &v)) { *val = v; return 1; }
            } else if (extra == 4u) {            /* miss( */
                p = xp_find(0x96C798u);
                if (p != NULL && xp_get(p, lk, &v)) { *val = v; return 1; }
                p = xp_find(0x96BC8Cu);
                if (p != NULL) {
                    xf_fourcc(name, k4);
                    if (xp_get(p, k4, &v)) { *val = v; return 0; }
                }
                return -1;
            } else if (extra == 5u) {            /* stat( */
                p = xp_find(0x96C800u);
                if (p != NULL && xp_get(p, lk, &v)) { *val = v; return 1; }
                if (xf_eq(lk, "base")) { *val = 1; return 0; }
                if (xf_eq(lk, "mod")) { *val = 2; return 0; }
                *val = 0;
                return 0;
            }
        }
    }
    /* default: fourcc into the skillcalc pool */
    p = xp_find(0x96BC6Cu);
    if (p != NULL) {
        xf_fourcc(name, k4);
        if (xp_get(p, k4, &v)) { *val = v; return 0; }
    }
    return -1;
}

/* arity (FUN_006c1820 + LAB_006119e0 / LAB_00631490) */
static int xf_arity(uint8_t op, uint32_t val, int itemspath) {
    if (op == XB_FUNC)
        return (itemspath || val != 6u) ? 2 : 3;
    if (op >= XB_LE && op <= XB_POW) return 2;
    if (op == XB_NEG) return 1;
    if (op == XB_TERN) return 3;
    return 0;
}

/* shunt (FUN_006c18a0): pop >= precedence, maybe push. tok 0 = final
 * flush + NUL terminator; tok 3 (',') and 0x17 (':') pop only. */
static int xf_shunt(uint8_t *out, size_t *n, xfst *st, int tok,
                    uint32_t val, int itemspath) {
    while (st->depth > 0) {
        uint8_t top = st->op[st->depth - 1];
        int ar;
        if (top == XB_FUNC) break;
        if (tok == XT_RP) break;
        if (top >= XB_COLON) break;
        if (xf_prec[top] < (uint8_t)tok) break;
        ar = xf_arity(top, st->val[st->depth - 1], itemspath);
        if (st->bal < ar) return 0;
        if (*n >= XFC_CAP) return 0;
        out[(*n)++] = top;
        st->depth--;
        st->bal += 1 - ar;
    }
    if (tok == XB_COLON || tok == XT_COMMA + 1) return 1;
    if (tok == 0) {
        if (*n == 0) return 0;             /* nothing emitted: failure */
        if (*n >= XFC_CAP) return 0;
        out[(*n)++] = 0;
        return 1;
    }
    if (st->depth >= (int)XFC_MAXOP) return 0;
    st->op[st->depth] = (uint8_t)tok;
    st->val[st->depth] = val;
    st->depth++;
    return 1;
}

/* case ')' (FUN_006c1ae0 0x006c1b94): pop to the '(' sentinel, emitting
 * operators; function markers emit op 0x01 + low byte of the function
 * id. The sentinel/marker itself pops without output. */
static int xf_flush_rparen(uint8_t *out, size_t *n, xfst *st,
                           int itemspath) {
    uint8_t top;
    int ar;
    if (st->depth <= 0) return 0;
    for (;;) {
        top = st->op[st->depth - 1];
        if (top == XB_SENT) break;
        ar = xf_arity(top, st->val[st->depth - 1], itemspath);
        if (st->bal < ar) return 0;
        if (*n >= XFC_CAP) return 0;
        out[(*n)++] = top;
        st->bal += 1 - ar;
        if (top == XB_FUNC) {
            if (*n >= XFC_CAP) return 0;
            out[(*n)++] = (uint8_t)st->val[st->depth - 1];
            break;
        }
        st->depth--;
        if (st->depth <= 0) return 0;
    }
    if (st->depth <= 0) return 0;
    top = st->op[st->depth - 1];
    if (top == XB_SENT || top == XB_FUNC) {
        st->depth--;
        return 1;
    }
    return 0;
}

/* const/name emitters (FUN_006c19c0 / FUN_006c1a50): byte/word/dword
 * by signed magnitude, op base 7 for constants, 4 for names */
static int xf_emit(uint8_t *out, size_t *n, uint32_t v, int isname) {
    uint8_t base = isname ? 4u : 7u;
    if (v + 0x80u < 0x100u) {
        if (*n + 2 > XFC_CAP) return 0;
        out[(*n)++] = base;
        out[(*n)++] = (uint8_t)v;
    } else if (v + 0x8000u < 0x10000u) {
        if (*n + 3 > XFC_CAP) return 0;
        out[(*n)++] = (uint8_t)(base + 1u);
        out[(*n)++] = (uint8_t)(v & 0xFFu);
        out[(*n)++] = (uint8_t)((v >> 8) & 0xFFu);
    } else {
        if (*n + 5 > XFC_CAP) return 0;
        out[(*n)++] = (uint8_t)(base + 2u);
        out[(*n)++] = (uint8_t)(v & 0xFFu);
        out[(*n)++] = (uint8_t)((v >> 8) & 0xFFu);
        out[(*n)++] = (uint8_t)((v >> 16) & 0xFFu);
        out[(*n)++] = (uint8_t)((v >> 24) & 0xFFu);
    }
    return 1;
}

static uint32_t xf_pop(uint32_t *st, int *sp) {
    if (*sp < 1) return 0;
    return st[--*sp];
}

static void xf_push(uint32_t *st, int *sp, uint32_t v) {
    if (*sp < 0x40) st[(*sp)++] = v;
}

/* fold evaluator (FUN_006c0bc0 with no function table): signed 32-bit
 * semantics, division by zero pushes 0 */
static uint32_t xf_eval(const uint8_t *c, size_t n) {
    uint32_t st[0x40];
    int sp = 0;
    size_t i = 0;
    while (i < n) {
        uint8_t op = c[i++];
        if (op == 0) break;
        if (op == 7 || op == 4) {
            int32_t v;
            if (i + 1 > n) return 0;
            v = (int32_t)(int8_t)c[i];
            i += 1;
            xf_push(st, &sp, (uint32_t)v);
        } else if (op == 8 || op == 5) {
            int16_t v;
            if (i + 2 > n) return 0;
            memcpy(&v, c + i, 2);
            i += 2;
            xf_push(st, &sp, (uint32_t)(int32_t)v);
        } else if (op == 9 || op == 6) {
            uint32_t v;
            if (i + 4 > n) return 0;
            memcpy(&v, c + i, 4);
            i += 4;
            xf_push(st, &sp, v);
        } else if (op == XB_FUNC) {
            xf_push(st, &sp, 0);           /* no table: pushes 0 */
        } else if (op >= XB_LE && op <= XB_TERN) {
            uint32_t r = xf_pop(st, &sp);      /* right operand (first) */
            uint32_t l = xf_pop(st, &sp);      /* left operand (second) */
            int32_t a = (int32_t)l, b = (int32_t)r;
            uint32_t v;
            switch (op) {
            case XB_LT: v = (uint32_t)(a <  b); break;
            case XB_GT: v = (uint32_t)(a >  b); break;
            case XB_LE: v = (uint32_t)(a <= b); break;
            case XB_GE: v = (uint32_t)(a >= b); break;
            case XB_EQ: v = (uint32_t)(l == r); break;
            case XB_NE: v = (uint32_t)(l != r); break;
            case XB_ADD: v = l + r; break;
            case XB_SUB: v = l - r; break;
            case XB_MUL: v = l * r; break;
            case XB_DIV:
                if (r == 0) v = 0;
                else if (l == 0x80000000u && b == -1) v = l;
                else v = (uint32_t)(a / b);
                break;
            case XB_POW:
                if (b <= 0) v = 1;
                else {
                    v = l;
                    while (b > 1) { v *= l; b--; }
                }
                break;
            case XB_NEG: v = 0u - l; break;
            default: { /* XB_TERN: else, then, cond */
                uint32_t e = r, t = l;
                uint32_t cond = xf_pop(st, &sp);
                v = (cond != 0) ? t : e;
                break;
            }
            }
            xf_push(st, &sp, v);
        } else {
            break; /* unknown op: executor default returns stack top */
        }
    }
    return (sp >= 1) ? st[sp - 1] : 0u;
}

/* one tokenizer step (FUN_006c11c0). Returns the new position, or NULL
 * for end-of-stream (the exe's NULL return also ends the token loop). */
static const char *xf_token(const char *p, int itemspath, const xfst *st,
                            int prev_tok, int *tok, uint32_t *val) {
    char name[256];
    size_t nn;
    int mode, fid;
    uint32_t extra, v;
    int r;
    while (*p != '\0' && (xf_isspace(*p) || *p == '"')) p++;
    if (*p == '\0') return NULL;
    if (xf_isdigit(*p)) {
        uint32_t acc = 0;
        while (xf_isdigit(*p)) {
            acc = *p - '0' + acc * 10u;
            p++;
        }
        *tok = XT_NUM;
        *val = acc;
        return p;
    }
    if (*p == '\'') {
        p++;
        nn = 0;
        while (*p != '\0' && *p != '\'') {
            if (nn < 0xFF) name[nn++] = *p;
            p++;
        }
        if (*p == '\'') p++;
        name[nn] = '\0';
        mode = (st->depth > 0) ? st->op[st->depth - 1] : prev_tok;
        extra = (st->depth > 0) ? st->val[st->depth - 1] : 0u;
        r = xf_resolve(name, mode, extra, itemspath, &v);
        if (r < 0) { *tok = XT_NUM; *val = 0u; return p; }
        *tok = r ? XT_NUM : XT_NAME;
        *val = v;
        return p;
    }
    if (xf_isalpha(*p)) {
        nn = 0;
        while (xf_isalnum(*p)) {
            if (nn < 0xFF) name[nn++] = *p;
            p++;
        }
        name[nn] = '\0';
        while (xf_isspace(*p)) p++;
        if (*p == '(' && (fid = xf_funcid(name, itemspath)) >= 0) {
            *tok = XT_FUNC;
            *val = (uint32_t)fid;
            p++;                            /* consumes the '(' */
            return p;
        }
        mode = (st->depth > 0) ? st->op[st->depth - 1] : prev_tok;
        extra = (st->depth > 0) ? st->val[st->depth - 1] : 0u;
        r = xf_resolve(name, mode, extra, itemspath, &v);
        if (r < 0) { *tok = XT_NUM; *val = 0u; return p; }
        *tok = r ? XT_NUM : XT_NAME;
        *val = v;
        return p;
    }
    if (*p == '.') {
        p++;
        nn = 0;
        while (xf_isalnum(*p)) {
            if (nn < 0xFF) name[nn++] = *p;
            p++;
        }
        name[nn] = '\0';
        mode = (st->depth > 0) ? st->op[st->depth - 1] : prev_tok;
        extra = (st->depth > 0) ? st->val[st->depth - 1] : 0u;
        r = xf_resolve(name, mode, extra, itemspath, &v);
        if (r < 0) return NULL;             /* '.'-miss ends the stream */
        *tok = XT_NUM;                      /* always a NUMBER token */
        *val = v;
        return p;
    }
    switch (*p) {
    case '(': *tok = XT_LP;    p++; return p;
    case ')': *tok = XT_RP;    p++; return p;
    case ',': *tok = XT_COMMA; p++; return p;
    case '+': *tok = XT_PLUS;  p++; return p;
    case '-': *tok = XT_MINUS; p++; return p;
    case '*': *tok = XT_MUL;   p++; return p;
    case '/': *tok = XT_DIV;   p++; return p;
    case '?': *tok = XT_Q;     p++; return p;
    case ':': *tok = XT_COLON; p++; return p;
    case '^': *tok = XT_POW;   p++; return p;
    case '<':
        p++;
        if (*p == '=') { *tok = XT_LE; p++; } else *tok = XT_LT;
        return p;
    case '>':
        p++;
        if (*p == '=') { *tok = XT_GE; p++; } else *tok = XT_GT;
        return p;
    case '=':
        p++;
        if (*p == '=') { *tok = XT_EQ; p++; return p; }
        return NULL;
    case '!':
        p++;
        if (*p == '=') { *tok = XT_NE; p++; return p; }
        return NULL;
    default:
        return NULL;
    }
}

/* FUN_006c1ae0: returns the compiled byte length (incl. NUL), 0 on
 * failure. An empty result means the caller writes 0xFFFFFFFF. */
static size_t xf_compile(const char *cell, int itemspath, uint8_t *out) {
    xfst st;
    const char *p = cell;
    size_t n = 0;
    int last_operand = 0, nofold = 0, prev_tok = 0, tok;
    uint32_t val;
    memset(&st, 0, sizeof st);
    for (;;) {
        const char *q = xf_token(p, itemspath, &st, prev_tok, &tok, &val);
        if (q == NULL) break;
        p = q;
        prev_tok = tok;
        switch (tok) {
        case XT_LP:
            if (st.depth >= (int)XFC_MAXOP) return 0;
            st.op[st.depth] = XB_SENT;
            st.val[st.depth] = 0;
            st.depth++;
            last_operand = 0;
            break;
        case XT_RP:
            if (!xf_flush_rparen(out, &n, &st, itemspath)) return 0;
            last_operand = 0;
            break;
        case XT_COMMA:
            /* the exe shunts commas with bytecode token 3 (pop-only,
             * never pushed; token 2 would pop the '(' sentinel) */
            if (!xf_shunt(out, &n, &st, XT_COMMA + 1, 0, itemspath)) return 0;
            last_operand = 0;
            break;
        case XT_PLUS:
        case XT_MINUS:
        case XT_MUL:
        case XT_DIV:
        case XT_POW:
        case XT_Q:
        case XT_COLON:
        case XT_LE: case XT_LT: case XT_GT:
        case XT_GE: case XT_EQ: case XT_NE: {
            int op;
            if (tok == XT_PLUS) op = XB_ADD;
            else if (tok == XT_MINUS)
                op = last_operand ? XB_SUB : XB_NEG;
            else if (tok == XT_MUL) op = XB_MUL;
            else if (tok == XT_DIV) op = XB_DIV;
            else if (tok == XT_POW) op = XB_POW;
            else if (tok == XT_Q) op = XB_TERN;
            else if (tok == XT_COLON) op = XB_COLON;
            else if (tok == XT_LE) op = XB_LE;
            else if (tok == XT_LT) op = XB_LT;
            else if (tok == XT_GT) op = XB_GT;
            else if (tok == XT_GE) op = XB_GE;
            else if (tok == XT_EQ) op = XB_EQ;
            else op = XB_NE;
            if (!xf_shunt(out, &n, &st, op, 0, itemspath)) return 0;
            last_operand = 0;
            break;
        }
        case XT_NUM:
            if (!xf_emit(out, &n, val, 0)) return 0;
            st.bal += 1;
            last_operand = 1;
            break;
        case XT_NAME:
            if (!xf_emit(out, &n, val, 1)) return 0;
            st.bal += 1;
            last_operand = 1;
            nofold = 1;
            break;
        case XT_FUNC:
            if (st.depth >= (int)XFC_MAXOP) return 0;
            st.op[st.depth] = XB_FUNC;
            st.val[st.depth] = val;
            st.depth++;
            last_operand = 1;
            nofold = 1;
            break;
        default:
            return 0;
        }
    }
    if (!xf_shunt(out, &n, &st, 0, 0, itemspath)) return 0;
    if (!nofold) {
        uint32_t v = xf_eval(out, n);      /* constant folding */
        uint8_t folded[XFC_CAP];
        size_t k = 0;
        if (!xf_emit(folded, &k, v, 0)) return 0;
        memcpy(out, folded, k);
        n = k;
        if (!xf_shunt(out, &n, &st, 0, 0, itemspath)) return 0;
    }
    return n;
}

/* the three formula caches (exe: DAT_0096bc78 / DAT_0096bc84 /
 * DAT_0096bcd0). The exe restarts them per table — every reference
 * table's first formula sits at offset 0 — so one buffer reset by
 * accept_table is equivalent. */
static uint8_t g_fcache[0x20000];
static size_t g_fcache_len;

static void xc_formula_reset(void) { g_fcache_len = 0; }

static uint32_t xc_formula(uint32_t cb_va, const char *cell) {
    uint8_t buf[XFC_CAP];
    size_t len;
    int itemspath = (cb_va == 0x631530u);
    if (cell == NULL || cell[0] == '\0') return 0xFFFFFFFFu;
    len = xf_compile(cell, itemspath, buf);
    if (len == 0) return 0xFFFFFFFFu;      /* empty cell / compile fail */
    if (g_fcache_len + len > sizeof g_fcache) return 0xFFFFFFFFu;
    memcpy(g_fcache + g_fcache_len, buf, len);
    g_fcache_len += len;
    return (uint32_t)(g_fcache_len - len);
}

/* ------------------------------------------------------------------ *
 * Env
 * ------------------------------------------------------------------ */

static uint32_t parse_ll(const char *s) {
    long long v = 0;
    int neg = 0;
    if (s == NULL) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '+' || *s == '-') { neg = (*s == '-'); s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return (uint32_t)(neg ? -v : v);
}

static uint32_t x_lookup(void *ud, uint32_t link, const char *key) {
    xpool *p;
    uint32_t v;
    (void)ud;
    if (key == NULL) key = "";
    if (link == D2R_XC_LINK_STRPOOL) {
        int i;
        if (key[0] == '\0') return XSTR_EMPTY;
        for (i = 0; i < g_tbls_n; i++) {
            if (x_tbl_probe(&g_tbls[i], key, &v))
                return v + g_tbl_base[i];
        }
        return XSTR_EMPTY; /* missing keys collapse to the empty entry */
    }
    if (link == 0x96C5E8u) { /* treasure classes: tcx row + 161 */
        uint16_t ci;
        uint32_t r;
        char lk[XKEYLEN];
        if (key[0] == '\0' || !g_tcx_ok) return 0u;
        ci = xt_col(&g_tcx, "Treasure Class");
        if (ci == 0xFFFFu) return 0u;
        xlc(lk, sizeof lk, key);
        for (r = 0; r < g_tcx.nrows; r++) {
            const char *cell =
                (ci < g_tcx.row_ncells[r]) ? g_tcx.rows[r][ci] : "";
            char lc[XKEYLEN];
            xlc(lc, sizeof lc, cell);
            if (strcmp(lc, lk) == 0)
                return r + 161u;
        }
        return 0xFFFFu;
    }
    if (link == 0x611BD0u || link == 0x611C70u || link == 0x631530u) {
        /* formula bytecode writers: compile the cell and return the
         * cache offset (FUN_006118b0); empty/failed cells are -1 with
         * no cache growth */
        return xc_formula(link, key);
    }
    if (link == 0x6336A0u) {
        /* param writer: numeric parses, names resolve via skills */
        char lk[XKEYLEN];
        const char *q;
        int numeric;
        if (key[0] == '\0') return 0u;
        xlc(lk, sizeof lk, key);
        numeric = lk[0] != '\0';
        for (q = lk; *q != '\0'; q++) {
            if (*q < '0' || *q > '9') { numeric = 0; break; }
        }
        if (numeric) return parse_ll(lk);
        p = xp_find(0x96BCA0u);
        if (p != NULL && xp_get(p, key, &v)) return v;
        return 0u;
    }
    p = xp_find(link);
    if (p == NULL) return 0xFFFFFFFFu;
    if (key[0] == '\0') return p->miss;
    if (xp_get(p, key, &v)) return v;
    return p->miss;
}

static uint32_t x_reg(void *ud, uint32_t link, const char *key) {
    xpool *p;
    char lk[XKEYLEN];
    uint32_t i;
    (void)ud;
    p = xp_find(link);
    if (p == NULL || key == NULL) return 0xFFFFu;
    xlc(lk, sizeof lk, key);
    for (i = 0; i < p->n; i++) {
        if (strcmp(p->keys[i], lk) == 0) return p->vals[i];
    }
    if (p->n >= p->cap) return 0xFFFFu;
    memcpy(p->keys[p->n], lk, XKEYLEN);
    p->keys[p->n][XKEYLEN - 1] = '\0';
    return p->n++;
}

/* The exe's decimal conversion — FUN_006bd780 numeric case, disassembly
 * 0x006bde15..0x006bde31: acc = 0; for EVERY byte up to the NUL (no
 * whitespace skip, no digit filter, no '+' handling), acc = acc*10 +
 * (signed char)c - '0' in 32-bit wraparound; then if the FIRST byte is
 * '-' the whole fold is negated (0x006bde39/0x006bde3e NEG). An empty
 * cell folds to 0; " " folds to -16; " 12" to -1588. The write dispatch
 * (0x006bde4f/0x006bde56, jump table 0x006be0f4 / index bytes
 * 0x006be10c) stores this value per type: 2/8 int, 3 word, 4/6 byte,
 * 5 byte iff the cell was non-empty, 26 bit set/clear on acc != 0.
 * The fold census (tests/glm_wave2/excel_microdigs_test.py) proves the
 * seven ' ' cells of misc TMogMin/TMogMax + skills scroll are the only
 * of 279,724 numeric-bound cells where this differs from atol. This is
 * also the production parse now (excel_compile.c xc_fold, adopted from
 * this model); the units below pin it byte-for-byte. */
static int32_t x_fold(const char *s) {
    uint32_t acc = 0;
    const char *p = s;
    int neg = 0;
    if (p == NULL) return 0;
    if (*p == '-') {
        neg = 1;
        p++;
    }
    while (*p != '\0') {
        int32_t c = (int8_t)*p++; /* MOVSX: sign-extended byte */
        acc = acc * 10u + (uint32_t)(c - 48);
    }
    if (neg) acc = 0u - acc;
    return (int32_t)acc;
}

static void x_callback(void *ud, uint32_t va, uint8_t sel,
                       const char *cell, uint8_t *rec, uint16_t stride) {
    (void)ud;
    if (va == 0x659990u) { /* monpreset Place */
        xpool *su = xp_find(0x96C708u);
        xpool *mp = xp_find(0x96C6D0u);
        xpool *ms = xp_find(0x96C6ACu);
        char lk[XKEYLEN];
        uint32_t v = 0, kind = 0;
        if (stride < 4) return;
        xlc(lk, sizeof lk, cell != NULL ? cell : "");
        if (su != NULL && xp_get(su, lk, &v)) kind = 2;
        else if (mp != NULL && xp_get(mp, lk, &v)) kind = 0;
        else if (ms != NULL && xp_get(ms, lk, &v)) kind = 1;
        rec[1] = (uint8_t)kind;
        rec[2] = (uint8_t)(v & 0xFF);
        rec[3] = (uint8_t)((v >> 8) & 0xFF);
        return;
    }
    if (va == 0x657010u) { /* monstats2 selector k — FUN_00657010 */
        xpool *cc = xp_find(0x96BCB0u);
        uint8_t k = sel;
        uint16_t cnt_off = (uint16_t)(0x15u + k);
        uint16_t win_off = (uint16_t)(0x26u + 12u * k);
        char buf[160];
        char *comps[12];
        int ncomp = 0;
        char *q, *s;
        uint32_t agg;
        size_t i;
        if (cnt_off >= stride || (uint16_t)(win_off + 12u) > stride)
            return;
        rec[cnt_off] = 0;
        for (i = 0; i < 12; i++) rec[win_off + i] = 0xFF;
        if (cell != NULL) {
            snprintf(buf, sizeof buf, "%s", cell);
            s = buf;
            if (*s == '"') s++; /* strip one leading quote, truncate at
                                 * the next (all quotes -> NUL) */
            for (q = s; *q != '\0'; q++) {
                if (*q == '"') { *q = '\0'; break; }
            }
            /* comma tokens; an empty or >4-char token ends the scan
             * UNCOUNTED, at most 12 codes are stored */
            for (;;) {
                q = strchr(s, ',');
                if (q != NULL) *q = '\0';
                if (*s == '\0' || strlen(s) > 4) break;
                if (ncomp < 12) comps[ncomp++] = s;
                if (q == NULL) break;
                s = q + 1;
                if (ncomp > 11) break;
            }
        }
        rec[cnt_off] = (uint8_t)ncomp;
        for (i = 0; i < 12; i++) {
            uint32_t v = 0xFF;
            if ((int)i < ncomp && cc != NULL) (void)xp_get(cc, comps[i], &v);
            rec[win_off + i] = (uint8_t)v;
        }
        /* selector 15 (S8v, last) with a present cell also writes the
         * 0x25 aggregate: sum of (count-1) over all 16 selector counts
         * with count > 1, clamped to 0xFE (FUN_00657010 tail) */
        if (cell != NULL && k == 15 && 0x25u < stride) {
            agg = 0;
            for (i = 0; i < 16; i++) {
                uint8_t c = rec[(uint16_t)(0x15u + i)];
                if (c > 1) agg += (uint32_t)c - 1u;
            }
            if (agg > 0xFEu) agg = 0xFEu;
            rec[0x25] = (uint8_t)agg;
        }
        return;
    }
    if (va == 0x669080u) { /* cubemain input — FUN_00668600 @ 0x00669080 */
        xpool *ity = xp_find(0x96C824u);
        xpool *items = xp_find(0u);
        xpool *uniq = xp_find(0x96C850u);
        xpool *sets = xp_find(0x96C844u);
        char buf[320];
        char a[XKEYLEN];
        char *s, *tags, *tok, *val, *nx;
        uint32_t v, row = 0;
        uint16_t base = (uint16_t)(0x14u + 8u * sel);
        uint16_t flags = 0, idx = 0, uid = 0;
        uint8_t qual = 0, qty = 0;
        if (cell == NULL) return; /* empty cell: subrecord stays zeroed */
        if (sel > 6 || (uint16_t)(base + 8u) > stride) return;
        snprintf(buf, sizeof buf, "%s", cell);
        s = buf;
        if (*s == '"') s++; /* the exe strips one leading quote, then
                             * truncates at the next (all quotes -> NUL) */
        for (tok = s; *tok != '\0'; tok++) {
            if (*tok == '"') { *tok = '\0'; break; }
        }
        if (*s == '\0') return;
        tags = strchr(s, ',');
        if (tags != NULL) *tags++ = '\0';
        /* head: "any" -> itemtypes -> items -> unique name -> set name
         * (pool lookups are gated on head length < 5; unique/set names
         * have no gate and add quality 7 / 5 plus the 1-based pool id) */
        if (strlen(s) < 5 && (xlc(a, sizeof a, s), strcmp(a, "any") == 0)) {
            flags |= 1u;
            idx = 0xFFFFu;
        } else if (strlen(s) < 5 && ity != NULL && xp_get(ity, s, &v)) {
            flags |= 2u;
            idx = (uint16_t)v;
        } else if (strlen(s) < 5 && items != NULL &&
                   xp_get(items, s, &v)) {
            flags |= 1u;
            idx = (uint16_t)v;
        } else if (uniq != NULL && xp_get(uniq, s, &row)) {
            flags |= 0x41u;
            qual = 7;
            uid = (uint16_t)(row + 1u);
            if (g_uniq_ok) {
                const char *code = xt_cell(&g_uniq, row,
                                           xt_col(&g_uniq, "code"));
                if (items != NULL && xp_get(items, code, &v))
                    idx = (uint16_t)v;
            }
        } else if (sets != NULL && xp_get(sets, s, &row)) {
            flags |= 0x41u;
            qual = 5;
            uid = (uint16_t)(row + 1u);
            if (g_sets_ok) {
                const char *code = xt_cell(&g_sets, row,
                                           xt_col(&g_sets, "item"));
                if (items != NULL && xp_get(items, code, &v))
                    idx = (uint16_t)v;
            }
        } else {
            return; /* exe returns 0: no unique/set/any match, no write */
        }
        /* tag tokens: name [= value]; unknown tag stops the scan */
        for (tok = tags; tok != NULL; tok = nx) {
            nx = strchr(tok, ',');
            if (nx != NULL) *nx++ = '\0';
            val = strchr(tok, '=');
            if (val != NULL) *val++ = '\0';
            if (strcmp(tok, "qty") == 0) {
                qty = (uint8_t)parse_ll(val);
            } else if (strcmp(tok, "low") == 0) qual = 1;
            else if (strcmp(tok, "nor") == 0) qual = 2;
            else if (strcmp(tok, "hiq") == 0) qual = 3;
            else if (strcmp(tok, "mag") == 0) qual = 4;
            else if (strcmp(tok, "set") == 0) qual = 5;
            else if (strcmp(tok, "rar") == 0) qual = 6;
            else if (strcmp(tok, "uni") == 0) qual = 7;
            else if (strcmp(tok, "crf") == 0) qual = 8;
            else if (strcmp(tok, "tmp") == 0) qual = 9;
            else if (strcmp(tok, "nos") == 0) flags |= 0x4u;
            else if (strcmp(tok, "sock") == 0) flags |= 0x8u;
            else if (strcmp(tok, "eth") == 0) flags |= 0x10u;
            else if (strcmp(tok, "noe") == 0) flags |= 0x20u;
            else if (strcmp(tok, "upg") == 0) flags |= 0x80u;
            else if (strcmp(tok, "bas") == 0) flags |= 0x100u;
            else if (strcmp(tok, "exc") == 0) flags |= 0x200u;
            else if (strcmp(tok, "eli") == 0) flags |= 0x400u;
            else if (strcmp(tok, "nru") == 0) flags |= 0x800u;
            else break;
        }
        rec[base + 0] = (uint8_t)(flags & 0xFF);
        rec[base + 1] = (uint8_t)(flags >> 8);
        rec[base + 2] = (uint8_t)(idx & 0xFF);
        rec[base + 3] = (uint8_t)((idx >> 8) & 0xFF);
        rec[base + 4] = (uint8_t)(uid & 0xFF);
        rec[base + 5] = (uint8_t)((uid >> 8) & 0xFF);
        rec[base + 6] = qual;
        rec[base + 7] = qty;
        return;
    }
    if (va == 0x6690B0u) { /* cubemain output — FUN_00668a90 @ 0x006690B0 */
        xpool *ity = xp_find(0x96C824u);
        xpool *items = xp_find(0u);
        xpool *uniq = xp_find(0x96C850u);
        xpool *sets = xp_find(0x96C844u);
        char buf[320];
        char a[XKEYLEN];
        char *s, *tags, *tok, *val, *nx;
        uint32_t v, row = 0;
        uint16_t off16, preoff, sufoff;
        uint16_t flags = 0, idx = 0, uid = 0;
        uint8_t qual = 0, qty = 0, lvlb = 0, typ = 0;
        static const uint16_t k_out[3] = { 0x4Cu, 0xA0u, 0xF4u };
        if (cell == NULL || sel > 2) return;
        off16 = k_out[sel];
        if ((uint16_t)(off16 + 84u) > stride) return;
        snprintf(buf, sizeof buf, "%s", cell);
        s = buf;
        if (*s == '"') s++;
        for (tok = s; *tok != '\0'; tok++) {
            if (*tok == '"') { *tok = '\0'; break; }
        }
        if (*s == '\0') return;
        tags = strchr(s, ',');
        if (tags != NULL) *tags++ = '\0';
        /* head: portals (case-insensitive) -> "usetype"/"useitem"
         * (exact) -> items code -> itemtypes code -> unique/set name;
         * a total miss writes nothing */
        xlc(a, sizeof a, s);
        if (strcmp(a, "cow portal") == 0) typ = 1;
        else if (strcmp(a, "pandemonium portal") == 0) typ = 2;
        else if (strcmp(a, "pandemonium finale portal") == 0) typ = 3;
        else if (strcmp(s, "usetype") == 0) typ = 0xFF;
        else if (strcmp(s, "useitem") == 0) typ = 0xFE;
        else if (strlen(s) < 5 && items != NULL && xp_get(items, s, &v)) {
            typ = 0xFC;
            idx = (uint16_t)v;
        } else if (strlen(s) < 5 && ity != NULL && xp_get(ity, s, &v)) {
            typ = 0xFD;
            idx = (uint16_t)v;
        } else if (uniq != NULL && xp_get(uniq, s, &row)) {
            const char *code;
            flags |= 8u;
            typ = 0xFC;
            qual = 7;
            uid = (uint16_t)(row + 1u);
            if (g_uniq_ok) {
                code = xt_cell(&g_uniq, row, xt_col(&g_uniq, "code"));
                if (items != NULL && xp_get(items, code, &v))
                    idx = (uint16_t)v;
                v = parse_ll(xt_cell(&g_uniq, row, xt_col(&g_uniq, "lvl")));
                lvlb = (uint8_t)v;
            }
        } else if (sets != NULL && xp_get(sets, s, &row)) {
            const char *code;
            flags |= 8u;
            typ = 0xFC;
            qual = 5;
            uid = (uint16_t)(row + 1u);
            if (g_sets_ok) {
                code = xt_cell(&g_sets, row, xt_col(&g_sets, "item"));
                if (items != NULL && xp_get(items, code, &v))
                    idx = (uint16_t)v;
                v = parse_ll(xt_cell(&g_sets, row, xt_col(&g_sets, "lvl")));
                lvlb = (uint8_t)v;
            }
        } else {
            return;
        }
        preoff = 0x0cu; /* pre=/suf= lists pack successive u16 slots */
        sufoff = 0x12u;
        for (tok = tags; tok != NULL; tok = nx) {
            nx = strchr(tok, ',');
            if (nx != NULL) *nx++ = '\0';
            val = strchr(tok, '=');
            if (val != NULL) *val++ = '\0';
            if (strcmp(tok, "qty") == 0) {
                qty = (uint8_t)parse_ll(val);
            } else if (strcmp(tok, "pre") == 0) {
                if ((uint16_t)(off16 + preoff + 2u) <=
                    (uint16_t)(off16 + 84u)) {
                    v = parse_ll(val);
                    rec[off16 + preoff] = (uint8_t)(v & 0xFF);
                    rec[off16 + preoff + 1] = (uint8_t)((v >> 8) & 0xFF);
                }
                preoff = (uint16_t)(preoff + 2u);
            } else if (strcmp(tok, "suf") == 0) {
                if ((uint16_t)(off16 + sufoff + 2u) <=
                    (uint16_t)(off16 + 84u)) {
                    v = parse_ll(val);
                    rec[off16 + sufoff] = (uint8_t)(v & 0xFF);
                    rec[off16 + sufoff + 1] = (uint8_t)((v >> 8) & 0xFF);
                }
                sufoff = (uint16_t)(sufoff + 2u);
            } else if (strcmp(tok, "low") == 0) qual = 1;
            else if (strcmp(tok, "nor") == 0) qual = 2;
            else if (strcmp(tok, "hiq") == 0) qual = 3;
            else if (strcmp(tok, "mag") == 0) qual = 4;
            else if (strcmp(tok, "set") == 0) qual = 5;
            else if (strcmp(tok, "rar") == 0) qual = 6;
            else if (strcmp(tok, "uni") == 0) qual = 7;
            else if (strcmp(tok, "crf") == 0) qual = 8;
            else if (strcmp(tok, "tmp") == 0) qual = 9;
            else if (strcmp(tok, "sock") == 0) {
                flags |= 0x2u;
                qty = (uint8_t)parse_ll(val); /* sock=N seeds the qty byte */
            }
            else if (strcmp(tok, "mod") == 0) flags |= 0x1u;
            else if (strcmp(tok, "eth") == 0) flags |= 0x4u;
            else if (strcmp(tok, "uns") == 0) flags |= 0x10u;
            else if (strcmp(tok, "rem") == 0) flags |= 0x20u;
            else if (strcmp(tok, "reg") == 0) { flags |= 0x40u; typ = 0xFF; }
            else if (strcmp(tok, "exc") == 0) flags |= 0x80u;
            else if (strcmp(tok, "eli") == 0) flags |= 0x100u;
            else if (strcmp(tok, "rep") == 0) flags |= 0x200u;
            else if (strcmp(tok, "rch") == 0) flags |= 0x400u;
            else break;
        }
        rec[off16 + 0] = (uint8_t)(flags & 0xFF);
        rec[off16 + 1] = (uint8_t)(flags >> 8);
        rec[off16 + 2] = (uint8_t)(idx & 0xFF);
        rec[off16 + 3] = (uint8_t)((idx >> 8) & 0xFF);
        rec[off16 + 4] = (uint8_t)(uid & 0xFF);
        rec[off16 + 5] = (uint8_t)((uid >> 8) & 0xFF);
        rec[off16 + 6] = qual;
        rec[off16 + 7] = qty;
        rec[off16 + 8] = typ;
        rec[off16 + 0xb] = lvlb; /* set/unique outputs carry the row lvl */
        return;
    }
}

static d2r_xc_env g_env;

/* ------------------------------------------------------------------ *
 * THE ACCEPTANCE
 * ------------------------------------------------------------------ */
static const char *k_tables[] = {
    "armor", "books", "compcode", "cubemain", "elemtypes", "events",
    "experience", "itemratio", "lvlmaze", "magicsuffix", "misc", "misscalc",
    "monai", "monequip", "monlvl", "monmode", "monplace", "monpreset",
    "monseq", "monstats2", "montype", "overlay", "properties", "setitems",
    "skillcalc", "skilldesc", "skills", "sounds", "states", "superuniques",
    "uniqueappellation", "uniqueitems", "uniqueprefix", "uniquesuffix",
    "uniquetitle", "weapons",
};

static int g_ref_ok = -1;

static void accept_table(const char *name, int *exact) {
    const d2r_xc_schema *sch = d2r_xc_schema_by_name(name);
    xtsv t;
    char path[512];
    FILE *f;
    long sz;
    uint8_t *ref;
    size_t ref_len = 0, out_len = 0;
    d2r_xc_table tab;
    d2r_xc_row *xrows;
    uint32_t r, kept;
    uint8_t *out;
    int rc;
    long i, ndiff = 0, first = -1;

    *exact = 0;
    if (g_ref_ok == 0 || sch == NULL) return;
    if (xt_load(&t, name) != 0) { g_ref_ok = 0; return; }

    snprintf(path, sizeof path, BINS_DIR "/%s.bin", name);
    f = fopen(path, "rb");
    if (f == NULL) { xt_free(&t); g_ref_ok = 0; return; }
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        xt_free(&t);
        g_ref_ok = 0;
        return;
    }
    ref = (uint8_t *)malloc((size_t)sz);
    ref_len = fread(ref, 1, (size_t)sz, f);
    fclose(f);

    xrows = (d2r_xc_row *)malloc(t.nrows * sizeof *xrows);
    for (r = 0; r < t.nrows; r++) {
        xrows[r].cells = (const char *const *)t.rows[r];
        xrows[r].ncells = t.row_ncells[r];
    }
    tab.schema = sch;
    tab.headers = (const char *const *)t.hdr;
    tab.nheaders = t.nhdr;
    tab.rows = xrows;
    tab.nrows = t.nrows;

    kept = d2r_xc_record_count(&tab);
    out = (uint8_t *)calloc(4 + (size_t)kept * sch->stride + 16, 1);
    xc_formula_reset(); /* the exe restarts the bytecode caches per table */
    rc = d2r_xc_compile(&tab, &g_env, out,
                        4 + (size_t)kept * sch->stride + 16, &out_len);
    if (rc != D2R_XC_OK) {
        printf("  %-20s COMPILE ERROR %s\n", name, d2r_xc_errstr(rc));
        free(out); free(xrows); free(ref); xt_free(&t);
        return;
    }
    {
        FILE *o;
        snprintf(path, sizeof path, OUT_DIR "/%s.bin", name);
        o = fopen(path, "wb");
        if (o != NULL) { fwrite(out, 1, out_len, o); fclose(o); }
    }

    if (out_len != ref_len) {
        first = (long)(out_len < ref_len ? out_len : ref_len);
        ndiff = -1;
        printf("  %-20s %7zu B  SIZE MISMATCH (emitted %zu)\n", name,
               ref_len, out_len);
    } else {
        for (i = 0; i < (long)ref_len; i++) {
            if (out[i] != ref[i]) {
                if (first < 0) first = i;
                ndiff++;
            }
        }
        *exact = (ndiff == 0);
    }
    if (!*exact && first >= 0) {
        long fd = first;
        if (fd >= 4 && sch->stride > 0) {
            uint32_t recno = (uint32_t)(fd - 4) / sch->stride;
            uint16_t coloff = (uint16_t)((fd - 4) % sch->stride);
            const d2r_xc_col *c;
            const char *col = "(hole)";
            for (c = sch->cols; c->type != 0; c++) {
                if (coloff >= c->off &&
                    coloff < (uint16_t)(c->off + c->width)) {
                    col = c->name;
                    break;
                }
            }
            printf("  %-20s %7zu B  FIRST-DIFF rec %u @0x%x (%s)\n",
                   name, ref_len, recno, coloff, col);
        }
    }
    free(out);
    free(xrows);
    free(ref);
    xt_free(&t);
}

/* ------------------------------------------------------------------ *
 * Authored-fixture units
 * ------------------------------------------------------------------ */
static void units(void) {
    d2r_xc_col cols[15];
    d2r_xc_schema sch;
    d2r_xc_table tab;
    d2r_xc_row row;
    const char *headers[15];
    const char *cells[15];
    static uint8_t out[128], out2[128];
    size_t out_len = 0, len2 = 0;
    int n = 0, i;

    /* formula-bytecode units (hand-derived from the decompiled FUN_006c1ae0
     * family and cross-checked against every reference record) */
    {
        static const struct {
            const char *cell;      /* skills-path formula               */
            const char *bytes;     /* expected compiled bytes           */
            size_t len;
        } fcases[] = {
            /* fold: no names/functions -> single const + NUL (const8
             * range is -128..127, so 200 is const16) */
            { "1+2", "\x07\x03\x00", 3 },
            { "5*40", "\x08\xc8\x00\x00", 4 },
            /* unary minus folds; NAME token blocks folding */
            { "-edmn", "\x04\x11\x15\x00", 4 },
            { "1+(lvl-1)*1",
              "\x07\x01\x04\x10\x07\x01\x11\x07\x01\x12\x10\x00", 12 },
            /* skill(): name -> NUMBER(row id); .field -> NUMBER(fourcc
             * index); marker emits 01 <funcid>; '*') shunts */
            { "skill('Dodge'.blvl)", "\x07\x0d\x07\x29\x01\x03\x00", 7 },
            { "(skill('Exploding Arrow'.blvl)) * par8",
              "\x07\x10\x07\x29\x01\x03\x04\x0f\x12\x00", 10 },
            /* min(...): bare names are NAME tokens; sklvl arity 3 */
            { "min(lvl*par7,85)", "\x04\x10\x04\x0e\x12\x07\x55\x01\x00\x00", 10 },
            { "sklvl('Holy Fire'.ln56.edmx)",
              "\x07\x66\x07\x04\x07\x12\x01\x06\x00", 9 },
            /* ternary: ':' compiles to nothing (op 0x17 pops only) */
            { "(lvl < 4) ?lvl:(2+lvl/3)",
              "\x04\x10\x07\x04\x0a\x04\x10\x07\x02\x04\x10"
              "\x07\x03\x13\x10\x16\x00", 17 },
            /* unknown identifier -> constant 0; rand() is no function;
             * par3/par4 are skillcalc rows 10/11 */
            { "\"rand(par3,par4)\"", "\x07\x00\x04\x0a\x04\x0b\x00", 7 },
            /* stat('x'.accr): .accr is NUMBER 0? no: NAME(0); ISC hit is
             * NUMBER(stat id) */
            { "stat('passive_fire_mastery'.accr)",
              "\x08\x49\x01\x07\x00\x01\x05\x00", 8 },
        };
        size_t fi;
        for (fi = 0; fi < sizeof fcases / sizeof fcases[0]; fi++) {
            uint8_t fb[XFC_CAP];
            size_t fl;
            if (!g_units_ref_ok && xf_hasident(fcases[fi].cell)) {
                unit_ref_skip("formula unit name resolution");
                continue;
            }
            fl = xf_compile(fcases[fi].cell, 0, fb);
            CHECK(fl == fcases[fi].len &&
                  (fl == 0 || memcmp(fb, fcases[fi].bytes, fl) == 0),
                  "formula unit '%s' (got %zu bytes)",
                  fcases[fi].cell, fl);
        }
        {   /* items-path resolver: bare names NAME(0); fold still applies */
            uint8_t fb[XFC_CAP];
            size_t fl = xf_compile("750", 1, fb);
            CHECK(fl == 4 && memcmp(fb, "\x08\xee\x02\x00", 4) == 0,
                  "formula unit items '750' folds to const16");
        }
        {   /* failure paths: empty and whitespace-only cells */
            uint8_t fb[XFC_CAP];
            CHECK(xf_compile("", 0, fb) == 0, "formula unit empty");
            CHECK(xf_compile("  \t ", 0, fb) == 0,
                  "formula unit whitespace-only");
        }
        {   /* unclosed paren: the final flush pops the sentinel byte into
             * the stream; the fold executor's default stops at it and
             * returns the stack top; lone '=' ends the stream early and
             * the prefix compiles truncated */
            uint8_t fb[XFC_CAP];
            size_t fl = xf_compile("(1+2", 0, fb);
            CHECK(fl == 3 && memcmp(fb, "\x07\x03\x00", 3) == 0,
                  "formula unit unclosed paren folds to stack top");
            fl = xf_compile("1=2", 0, fb);
            CHECK(fl == 3 && memcmp(fb, "\x07\x01\x00", 3) == 0,
                  "formula unit lone '=' truncates stream");
        }
    }

    /* microdigs units — the recovered decimal fold parse (FUN_006bd780
     * 0x006bde15..0x006bde31) and its two write shapes */
    {
        static const struct {
            const char *cell;
            int32_t want;
        } folds[] = {
            { "",           0     }, /* NUL at once                    */
            { " ",        -16     }, /* 0x20-0x30: THE misc/scroll cell */
            { "5",          5     },
            { "12",        12     },
            { "-5",        -5     }, /* leading '-' skips, then negates */
            { "-",          0     },
            { "+5",       -45     }, /* no '+' rule: 0x2b-0x30 = -5     */
            { " 12",    -1588     }, /* fold continues through spaces   */
            { "--1",       29     }, /* '-' folds as (0x2d-0x30) = -3   */
            { "4294967296", 0     }, /* 2^32 wraps to 0 in the u32 acc  */
            { "99999999999", 1215752191 },
            { "0",          0     },
        };
        size_t fi;
        for (fi = 0; fi < sizeof folds / sizeof folds[0]; fi++)
            CHECK(x_fold(folds[fi].cell) == folds[fi].want,
                  "fold '%s' == %d (got %d)", folds[fi].cell,
                  folds[fi].want, x_fold(folds[fi].cell));
        CHECK((uint8_t)(x_fold(" ") & 0xFF) == 0xF0,
              "fold ' ' stores 0xF0 = 240 (the exe's misc bytes)");
    }
    /* Production adoption: excel_compile.c xc_fold IS this parse, so the
     * fold fixtures below compile through the REGISTRY schemas directly
     * (the microdigs rebind copies + model callbacks are retired). */
    {   /* skills fold fixture (production writer, registry schema):
         * scroll ' ' sets byte 0x8 bit 4 (0x10), scroll '' clears (no-op
         * on zeroed records), warp stays the registry type-26 writer */
        static uint8_t mout[4 + 4 * 572];
        static const char *hdr[] = { "scroll", "warp", NULL };
        static const char *r0[] = { " ", "" }, *r1[] = { "", "1" };
        static const char *r2[] = { "", "" },  *r3[] = { "1", "1" };
        static const char *rh[] = { " ", "" };
        static const d2r_xc_row rows[] = {
            { r0, 2 }, { r1, 2 }, { r2, 2 }, { r3, 2 },
        };
        d2r_xc_table t;
        size_t ol = 0;
        uint32_t r;
        t.schema = d2r_xc_schema_by_name("skills");
        t.headers = hdr;
        t.nheaders = 2;
        t.rows = rows;
        t.nrows = 4;
        (void)rh;
        CHECK(d2r_xc_compile(&t, &g_env, mout, sizeof mout, &ol) ==
              D2R_XC_OK, "skills fold fixture compiles");
        CHECK(ol == 4 + 4 * 572, "skills fold out_len %zu", ol);
        for (r = 0; r < 4; r++) {
            static const uint8_t want[4] = { 0x10, 0x40, 0x00, 0x50 };
            CHECK(mout[4 + r * 572 + 0x8] == want[r],
                  "skills fold rec %u byte 0x8 == 0x%02x (got 0x%02x)",
                  (unsigned)r, want[r], mout[4 + r * 572 + 0x8]);
        }
    }
    {   /* misc fold fixture (production writer, registry schema):
         * TMog ' ' cells store 0xF0 (240), digits store unchanged,
         * empty stores 0 */
        static uint8_t mout[4 + 3 * 424];
        static const char *hdr[] = { "TMogMin", "TMogMax", NULL };
        static const char *r0[] = { " ", " " };
        static const char *r1[] = { "1", "2" };
        static const char *r2[] = { "", "" };
        static const d2r_xc_row rows[] = {
            { r0, 2 }, { r1, 2 }, { r2, 2 },
        };
        d2r_xc_table t;
        size_t ol = 0;
        t.schema = d2r_xc_schema_by_name("misc");
        t.headers = hdr;
        t.nheaders = 2;
        t.rows = rows;
        t.nrows = 3;
        CHECK(d2r_xc_compile(&t, &g_env, mout, sizeof mout, &ol) ==
              D2R_XC_OK, "misc fold fixture compiles");
        CHECK(ol == 4 + 3 * 424, "misc fold out_len %zu", ol);
        CHECK(mout[4 + 0x13a] == 0xF0 && mout[4 + 0x13b] == 0xF0,
              "misc fold ' ' -> 0xF0/0xF0 (got %02x/%02x)",
              mout[4 + 0x13a], mout[4 + 0x13b]);
        CHECK(mout[4 + 424 + 0x13a] == 1 && mout[4 + 424 + 0x13b] == 2,
              "misc fold digits unchanged");
        CHECK(mout[4 + 2 * 424 + 0x13a] == 0 &&
              mout[4 + 2 * 424 + 0x13b] == 0, "misc fold empty -> 0");
    }

#define ADDCOL(nm, ty_, ax_, of_, wd_, lk_) \
    do { cols[n].name = nm; cols[n].type = (uint8_t)(ty_); \
         cols[n].aux = (uint8_t)(ax_); cols[n].off = (uint16_t)(of_); \
         cols[n].width = (uint8_t)(wd_); cols[n].link = (uint32_t)(lk_); \
         n++; \
    } while (0)
    ADDCOL("s",      1, 7, 0, 8, 0);
    ADDCOL("i32",    2, 0, 8, 4, 0);
    ADDCOL("i16",    3, 0, 12, 2, 0);
    ADDCOL("i8",     4, 0, 14, 1, 0);
    ADDCOL("code",   9, 0, 15, 4, 0);
    ADDCOL("rcode", 10, 0, 19, 4, 0x0096BCB0u);
    ADDCOL("lk8",   13, 0, 23, 1, 0x0096BC34u);
    ADDCOL("reg16", 17, 0, 24, 2, 0x0096BCA8u);
    ADDCOL("lk32",  19, 0, 26, 4, 0x0096C7CCu);
    ADDCOL("lk16",  20, 0, 30, 2, 0x0096BCF0u);
    ADDCOL("lk8b",  21, 0, 32, 1, 0x0096C81Cu);
    ADDCOL("str22", 22, 0, 33, 2, 0);
    ADDCOL("bit0",  26, 0, 35, 1, 0);
    ADDCOL("bit5",  26, 5, 35, 1, 0);
    cols[n].type = 0;
#undef ADDCOL

    sch.name = "unit";
    sch.stride = 36;
    sch.cols = cols;
    i = 0;
    headers[i++] = "s"; headers[i++] = "i32"; headers[i++] = "i16";
    headers[i++] = "i8"; headers[i++] = "code"; headers[i++] = "rcode";
    headers[i++] = "lk8"; headers[i++] = "reg16"; headers[i++] = "lk32";
    headers[i++] = "lk16"; headers[i++] = "lk8b"; headers[i++] = "str22";
    headers[i++] = "bit0"; headers[i++] = "bit5";
    headers[i] = NULL;
    i = 0;
    cells[i++] = "hi"; cells[i++] = "-1"; cells[i++] = "65535";
    cells[i++] = "300"; cells[i++] = ""; cells[i++] = "ab";
    cells[i++] = "sor"; cells[i++] = "evt"; cells[i++] = "x";
    cells[i++] = ""; cells[i++] = ""; cells[i++] = "";
    cells[i++] = "1"; cells[i++] = "0";
    cells[i] = NULL;

    row.cells = cells;
    row.ncells = 14;
    tab.schema = &sch;
    tab.headers = headers;
    tab.nheaders = 14;
    tab.rows = &row;
    tab.nrows = 1;

    /* run with the recovered wiring (pools prebuilt from the census txts;
     * see accept wiring below) — d2r_xc_compile itself is env-agnostic */
    CHECK(d2r_xc_compile(&tab, &g_env, out, sizeof out, &out_len) == D2R_XC_OK,
          "unit compile");
    CHECK(out_len == 4 + 36, "out_len %zu", out_len);
    CHECK(memcmp(out, "\x01\x00\x00\x00", 4) == 0, "u32 count header");
    CHECK(memcmp(out + 4, "hi\0\0\0\0\0", 8) == 0, "type 1 NUL pad");
    CHECK(memcmp(out + 12, "\xff\xff\xff\xff", 4) == 0, "type 2 -1 wraps");
    CHECK(memcmp(out + 16, "\xff\xff", 2) == 0, "type 3 65535");
    CHECK(out[4 + 14] == 0x2C, "type 4 300 wraps to 0x2C");
    CHECK(memcmp(out + 4 + 15, "    ", 4) == 0, "type 9 empty = spaces");
    CHECK(memcmp(out + 4 + 19, "ab  ", 4) == 0, "type 10 space pad");
    CHECK(out[4 + 23] == 1, "type 13 charclass sor=1");
    {   /* type 17: the events pool is prebuilt from events.txt (13
         * names); the row's key appends at the pool's tail index */
        xpool *ev = xp_find(0x96BCA8u);
        if (g_units_ref_ok)
            CHECK(out[4 + 24] == 13 && out[4 + 25] == 0,
                  "type 17 appends at prebuilt size (got %u,%u; pool n=%u)",
                  out[4 + 24], out[4 + 25], ev ? ev->n : 0);
        else
            unit_ref_skip("type 17 appends at prebuilt size");
    }
    CHECK(memcmp(out + 4 + 26, "\xff\xff\xff\xff", 4) == 0, "type 19 miss");
    CHECK(out[4 + 30] == 0xFF && out[4 + 31] == 0xFF, "type 20 miss");
    CHECK(out[4 + 32] == 0xFF, "type 21 miss");
    CHECK(out[4 + 33] == 0x06 && out[4 + 34] == 0x15,
          "type 22 empty = 5382");
    CHECK(out[4 + 35] == 0x01, "type 26 bit0 set");
    CHECK((out[4 + 35] & 0x20) == 0, "type 26 bit5 clear");

    { /* absent columns: exe missing-column path */
        const char *h2[] = { "s", "i32", NULL };
        const char *c2[] = { "x", "5", NULL };
        row.cells = c2; row.ncells = 2;
        tab.headers = h2; tab.nheaders = 2;
        CHECK(d2r_xc_compile(&tab, &g_env, out, sizeof out, &out_len)
              == D2R_XC_OK, "absent compile");
        CHECK(memcmp(out + 4, "x\0\0\0\0\0\0\0", 8) == 0,
              "absent: type 1 NULs");
        CHECK(memcmp(out + 12, "\x05\x00\x00\x00", 4) == 0,
              "absent: i32 present cell");
        CHECK(out[4 + 23] == 0xFF, "absent 13 = 0xFF");
        CHECK(out[4 + 30] == 0xFF && out[4 + 31] == 0xFF,
              "absent 20 = 0xFF");
        CHECK(out[4 + 33] == 0x00 && out[4 + 34] == 0x00,
              "absent 22 = 0x0000");
        CHECK(memcmp(out + 4 + 15, "\0\0\0\0", 4) == 0,
              "absent 9 = NULs");
        row.cells = cells; row.ncells = 14;
        tab.headers = headers; tab.nheaders = 14;
    }

    { /* marker row filtering */
        const char *c3[] = { "Expansion", "", "", "", "", "", "", "", "",
                             "", "", "", "", NULL };
        d2r_xc_row rows3[2];
        rows3[0].cells = c3; rows3[0].ncells = 14;
        rows3[1].cells = cells; rows3[1].ncells = 14;
        tab.rows = rows3; tab.nrows = 2;
        CHECK(d2r_xc_record_count(&tab) == 1, "Expansion row filtered");
        CHECK(d2r_xc_compile(&tab, &g_env, out, sizeof out, &out_len)
              == D2R_XC_OK, "marker compile");
        CHECK(out_len == 4 + 36, "marker row not emitted");
        tab.rows = &row; tab.nrows = 1;
    }

    CHECK(d2r_xc_compile(&tab, NULL, out, 8, &out_len) == D2R_XC_ERR_TRUNCATED,
          "truncated buffer rejected");
    {
        d2r_xc_col bad[2];
        d2r_xc_schema bsch;
        memset(bad, 0, sizeof bad);
        bad[0].name = "x"; bad[0].type = 2; bad[0].off = 34;
        bad[0].width = 4;
        bsch.name = "bad"; bsch.stride = 36; bsch.cols = bad;
        tab.schema = &bsch;
        CHECK(d2r_xc_compile(&tab, NULL, out, sizeof out, &out_len)
              == D2R_XC_ERR_SCHEMA, "off+width past stride rejected");
        tab.schema = &sch;
    }
    {   /* determinism: two back-to-back compiles, identical bytes */
        size_t la = 0, lb = 0;
        int ra = d2r_xc_compile(&tab, &g_env, out, sizeof out, &la);
        int rb = d2r_xc_compile(&tab, &g_env, out2, sizeof out2, &lb);
        CHECK(ra == D2R_XC_OK && rb == D2R_XC_OK && la == lb &&
              memcmp(out, out2, la) == 0,
              "deterministic output (ra=%d rb=%d la=%zu lb=%zu)", ra, rb,
              la, lb);
    }
    (void)out_len; (void)len2;

    CHECK(d2r_xc_schema_count() == 36, "registry has 36 tables (got %d)",
          d2r_xc_schema_count());
    CHECK(d2r_xc_schema_by_name("skills") != NULL, "skills present");
    CHECK(d2r_xc_schema_by_name("nope") == NULL, "unknown absent");
    CHECK(d2r_xc_schema_by_name("skills")->stride == 572, "skills stride");
    CHECK(d2r_xc_schema_by_name("misc")->cols ==
          d2r_xc_schema_by_name("armor")->cols, "items schema shared");
}

/* ------------------------------------------------------------------ *
 * main
 * ------------------------------------------------------------------ */
int main(void) {
    int nexact = 0, navail = 0;
    size_t i;

    pools_alloc();
    pools_build();
    tbls_load();
    g_units_ref_ok = (g_pool_loads_missing == 0 && g_tbls_n == 3);
    g_env.ud = NULL;
    g_env.lookup = x_lookup;
    g_env.reg = x_reg;
    g_env.callback = x_callback;

    units();
    printf("units: %d checks, %d failures, %d ref-skips\n",
           g_checks, g_fails, g_skips);

    {
        FILE *f = fopen(BINS_DIR "/books.bin", "rb");
        if (f != NULL) { fclose(f); g_ref_ok = 1; }
    }
    if (g_ref_ok == 1) {
        printf("acceptance (emitted vs reference; u32 count + records):\n");
        for (i = 0; i < sizeof k_tables / sizeof k_tables[0]; i++) {
            int exact = 0;
            accept_table(k_tables[i], &exact);
            navail++;
            if (exact) nexact++;
        }
        printf("ACCEPTANCE %d/%d bit-exact\n", nexact, navail);
    } else {
        printf("acceptance: SKIP (reference bins not staged under %s)\n",
               BINS_DIR);
    }

    pools_free();
    tbls_free();
    if (g_tcx_ok) xt_free(&g_tcx);
    if (g_uniq_ok) xt_free(&g_uniq);
    if (g_sets_ok) xt_free(&g_sets);
    printf("excel_compile: %d checks, %d failures, %d ref-skips\n",
           g_checks, g_fails, g_skips);
    return g_fails == 0 ? 0 : 1;
}
