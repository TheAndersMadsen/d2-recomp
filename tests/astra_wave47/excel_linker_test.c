/* Authored linker & environment regression tests for runtime/src/excel_compile.c
 * (d2r_xc_* public API). Exercises custom d2r_xc_env pools, multi-table shared
 * linkers, slot isolation, code/string/strpool/callback/formula columns,
 * built-in env==NULL fallback, absent-column defaults, Expansion filtering,
 * and schema/arg/truncation rejections. No game bytes or external fixtures. */
#include "d2r/excel_compile.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t read_le(const uint8_t *p, unsigned n) {
    uint32_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= (uint32_t)p[i] << (8u * i);
    return v;
}

typedef struct test_pool {
    uint32_t links[4];
    uint32_t counts[4];
    const char *keys[4][32];
    uint32_t nslots;
    uint32_t cb_calls;
} test_pool;

static int slot_find(test_pool *p, uint32_t link, int create) {
    for (uint32_t i = 0; i < p->nslots; ++i)
        if (p->links[i] == link) return (int)i;
    if (!create || p->nslots >= 4u) return -1;
    uint32_t idx = p->nslots++;
    p->links[idx] = link;
    p->counts[idx] = 0;
    return (int)idx;
}

static uint32_t pool_reg(void *ud, uint32_t link, const char *key) {
    test_pool *p = (test_pool *)ud;
    int s = slot_find(p, link, 1);
    assert(s >= 0 && key != NULL);
    for (uint32_t i = 0; i < p->counts[s]; ++i)
        if (strcmp(p->keys[s][i], key) == 0) return i;
    assert(p->counts[s] < 32u);
    p->keys[s][p->counts[s]] = key;
    return p->counts[s]++;
}

static uint32_t pool_lookup(void *ud, uint32_t link, const char *key) {
    test_pool *p = (test_pool *)ud;
    if (link == D2R_XC_LINK_STRPOOL && key != NULL) {
        if (strcmp(key, "StrHero") == 0) return 10042u;
        return 5382u;
    }
    int s = slot_find(p, link, 0);
    if (s < 0 || key == NULL) return UINT32_MAX;
    for (uint32_t i = 0; i < p->counts[s]; ++i)
        if (strcmp(p->keys[s][i], key) == 0) return i;
    return UINT32_MAX;
}

static void pool_cb(void *ud, uint32_t cb_va, uint8_t sel,
                    const char *cell, uint8_t *rec, uint16_t stride) {
    test_pool *p = (test_pool *)ud;
    p->cb_calls++;
    assert(cb_va == 0x00659990u && sel == 3u && stride >= 8u);
    rec[6] = (cell != NULL && cell[0] != '\0') ? (uint8_t)cell[0] : 0xEEu;
    rec[7] = sel;
}

static uint32_t pool_count(test_pool *p, uint32_t link) {
    int s = slot_find(p, link, 0);
    return s < 0 ? 0u : p->counts[s];
}

static void test_shared_env_and_slots(void) {
    test_pool pool;
    memset(&pool, 0, sizeof(pool));
    d2r_xc_env env = { &pool, pool_lookup, pool_reg, pool_cb };

    /* Table 1: type 17 registers string keys in slot 7; type 10 registers code
     * keys in slot 9; Expansion row is filtered out without registering. */
    const d2r_xc_col cols1[] = {
        { "id",   17u, 0u, 0u, 2u, 7u, 0u },
        { "code", 10u, 0u, 2u, 4u, 9u, 0u },
        { "cb",   23u, 0u, 6u, 0u, 0x00659990u, 3u },
        { NULL,    0u, 0u, 0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema s1 = { "reg_tbl", 8u, cols1 };
    const char *hdr1[] = { "code", "id", "cb" };
    const char *r0[] = { "abc", "Alpha", "X" };
    const char *r1[] = { "Expansion", "Ignored", "I" };
    const char *r2[] = { "xyz", "Beta", "" };
    const char *r3[] = { "",    "Alpha", "Z" };
    const d2r_xc_row rows1[] = {
        { r0, 3u }, { r1, 3u }, { r2, 3u }, { r3, 3u },
    };
    const d2r_xc_table t1 = { &s1, hdr1, 3u, rows1, 4u };
    uint8_t out[128];
    size_t len = 0;

    assert(d2r_xc_record_count(&t1) == 3u);
    assert(d2r_xc_compile(&t1, &env, out, sizeof(out), &len) == D2R_XC_OK);
    assert(len == 4u + 3u * 8u && read_le(out, 4u) == 3u);
    /* Row 0: id=0, code="abc ", cb=('X', 3) */
    assert(read_le(out + 4, 2u) == 0u && memcmp(out + 6, "abc ", 4) == 0);
    assert(out[10] == 'X' && out[11] == 3u);
    /* Row 1 (r2): id=1, code="xyz ", cb=(0xEE, 3) */
    assert(read_le(out + 12, 2u) == 1u && memcmp(out + 14, "xyz ", 4) == 0);
    assert(out[18] == 0xEEu && out[19] == 3u);
    /* Row 2 (r3): id=0 (deduped), code="    " (empty not registered), cb=('Z', 3) */
    assert(read_le(out + 20, 2u) == 0u && memcmp(out + 22, "    ", 4) == 0);
    assert(out[26] == 'Z' && out[27] == 3u);
    assert(pool_count(&pool, 7u) == 2u);
    assert(pool_count(&pool, 9u) == 2u);
    assert(pool.cb_calls == 3u);

    /* Table 2: resolves across widths (19=4B, 20=2B, 21=1B, 13=1B, 15=2B),
     * type 22 strpool (empty=5382), type 25 formula lookup, and slot isolation. */
    const d2r_xc_col cols2[] = {
        { "s4",  19u, 0u,  0u, 4u, 7u, 0u },
        { "s2",  20u, 0u,  4u, 2u, 7u, 0u },
        { "s1",  21u, 0u,  6u, 1u, 7u, 0u },
        { "c1",  13u, 0u,  7u, 1u, 9u, 0u },
        { "c2",  15u, 0u,  8u, 2u, 9u, 0u },
        { "str", 22u, 0u, 10u, 2u, D2R_XC_LINK_STRPOOL, 0u },
        { "f",   25u, 0u, 12u, 4u, 7u, 0u },
        { "iso", 19u, 0u, 16u, 4u, 8u, 0u }, /* unpopulated slot 8 -> miss */
        { NULL,   0u, 0u,  0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema s2 = { "ref_tbl", 20u, cols2 };
    const char *hdr2[] = { "s4", "s2", "s1", "c1", "c2", "str", "f", "iso" };
    const char *b0[] = { "Beta", "Alpha", "Beta", "xyz", "abc", "StrHero", "Alpha", "Alpha" };
    const char *b1[] = { "Miss", "Miss",  "Miss", "bad", "bad", "",        "Miss",  "Beta" };
    const d2r_xc_row rows2[] = { { b0, 8u }, { b1, 8u } };
    const d2r_xc_table t2 = { &s2, hdr2, 8u, rows2, 2u };

    assert(d2r_xc_compile(&t2, &env, out, sizeof(out), &len) == D2R_XC_OK);
    assert(len == 4u + 2u * 20u && read_le(out, 4u) == 2u);
    const uint8_t *rec0 = out + 4u;
    assert(read_le(rec0 + 0, 4u) == 1u && read_le(rec0 + 4, 2u) == 0u && rec0[6] == 1u);
    assert(rec0[7] == 1u && read_le(rec0 + 8, 2u) == 0u);
    assert(read_le(rec0 + 10, 2u) == 10042u);
    assert(read_le(rec0 + 12, 4u) == 0u);
    assert(read_le(rec0 + 16, 4u) == UINT32_MAX);

    const uint8_t *rec1 = out + 24u;
    assert(read_le(rec1 + 0, 4u) == UINT32_MAX && read_le(rec1 + 4, 2u) == 0xFFFFu && rec1[6] == 0xFFu);
    assert(rec1[7] == 0xFFu && read_le(rec1 + 8, 2u) == 0xFFFFu);
    assert(read_le(rec1 + 10, 2u) == 5382u);
    assert(read_le(rec1 + 12, 4u) == UINT32_MAX);
    assert(read_le(rec1 + 16, 4u) == UINT32_MAX);

    /* Lookups never mutate pool counts. */
    assert(pool_count(&pool, 7u) == 2u && pool_count(&pool, 9u) == 2u && pool_count(&pool, 8u) == 0u);
    puts("PASS: shared d2r_xc_env pools, slot isolation, code/string/strpool/callback/formula widths, Expansion filter");
}

static void test_absent_columns_and_fallback(void) {
    /* Absent-column policy: scalar=0, linker-backed(13/15/17/19/20/21/25)=0xFF, type 22=0x0000. */
    const d2r_xc_col cols[] = {
        { "num", 2u,  0u,  0u, 4u, 0u, 0u },
        { "c1",  13u, 0u,  4u, 1u, 100u, 0u },
        { "c2",  15u, 0u,  5u, 2u, 100u, 0u },
        { "reg", 17u, 0u,  7u, 2u, 101u, 0u },
        { "s4",  19u, 0u,  9u, 4u, 101u, 0u },
        { "s2",  20u, 0u, 13u, 2u, 101u, 0u },
        { "s1",  21u, 0u, 15u, 1u, 101u, 0u },
        { "str", 22u, 0u, 16u, 2u, D2R_XC_LINK_STRPOOL, 0u },
        { "frm", 25u, 0u, 18u, 4u, 102u, 0u },
        { NULL,   0u, 0u,  0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema s = { "absent_tbl", 22u, cols };
    const char *hdr[] = { "unrelated" };
    const char *r0[] = { "x" };
    const d2r_xc_row rows[] = { { r0, 1u } };
    const d2r_xc_table t = { &s, hdr, 1u, rows, 1u };
    uint8_t out[64];
    size_t len = 0;

    assert(d2r_xc_compile(&t, NULL, out, sizeof(out), &len) == D2R_XC_OK);
    assert(len == 26u && read_le(out, 4u) == 1u);
    const uint8_t *rec = out + 4u;
    assert(read_le(rec + 0, 4u) == 0u);
    for (unsigned i = 4u; i < 16u; ++i) assert(rec[i] == 0xFFu);
    assert(read_le(rec + 16, 2u) == 0u);
    assert(read_le(rec + 18, 4u) == UINT32_MAX);

    /* env==NULL built-in fallback pool registers and resolves in the same table. */
    const d2r_xc_col fb_cols[] = {
        { "k",   17u, 0u, 0u, 2u, 0x55000001u, 0u },
        { "ref", 19u, 0u, 2u, 4u, 0x55000001u, 0u },
        { NULL,   0u, 0u, 0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema fb_s = { "fb_tbl", 6u, fb_cols };
    const char *fb_hdr[] = { "k", "ref" };
    const char *f0[] = { "One", "One" };
    const char *f1[] = { "Two", "Missing" };
    const d2r_xc_row fb_rows[] = { { f0, 2u }, { f1, 2u } };
    const d2r_xc_table fb_t = { &fb_s, fb_hdr, 2u, fb_rows, 2u };
    assert(d2r_xc_compile(&fb_t, NULL, out, sizeof(out), &len) == D2R_XC_OK);
    assert(len == 16u && read_le(out + 4, 2u) == 0u && read_le(out + 6, 4u) == 0u);
    assert(read_le(out + 10, 2u) == 1u && read_le(out + 12, 4u) == UINT32_MAX);

    /* Determinism, error strings, registry & validation rejections. */
    uint8_t out2[64];
    size_t len2 = 0;
    assert(d2r_xc_compile(&fb_t, NULL, out2, sizeof(out2), &len2) == D2R_XC_OK);
    assert(len2 == len && memcmp(out, out2, len) == 0);
    assert(d2r_xc_compile(&fb_t, NULL, out, 15u, &len) == D2R_XC_ERR_TRUNCATED);
    assert(d2r_xc_compile(NULL, NULL, out, sizeof(out), &len) == D2R_XC_ERR_ARG);
    const d2r_xc_col bad_cols[] = {
        { "oob", 2u, 0u, 4u, 4u, 0u, 0u },
        { NULL,  0u, 0u, 0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema bad_s = { "bad", 6u, bad_cols };
    const d2r_xc_table bad_t = { &bad_s, NULL, 0u, NULL, 0u };
    assert(d2r_xc_compile(&bad_t, NULL, out, sizeof(out), &len) == D2R_XC_ERR_SCHEMA);
    assert(d2r_xc_schema_count() == 36);
    assert(d2r_xc_schema_by_name("skills") != NULL);
    assert(d2r_xc_schema_by_name("nonexistent") == NULL);
    assert(d2r_xc_errstr(D2R_XC_OK)[0] != '\0');
    puts("PASS: absent-column defaults, built-in fallback pool, determinism, rejections, 36-schema registry");
}

int main(void) {
    test_shared_env_and_slots();
    test_absent_columns_and_fallback();
    return 0;
}
