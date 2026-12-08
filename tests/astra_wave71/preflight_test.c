/* Authored standalone preflight checks for runtime/src/excel_compile.c
 * (d2r_xc_* public API). Link-time malloc/calloc/free wraps verify the
 * compiler's allocation-free contract (calls == 0, live == 0) across
 * primitives, fold-parse edge cases, linkers, absent columns, Expansion
 * filtering, zero-row tables, and error rejections. */
#include "d2r/excel_compile.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void __real_free(void *);
static size_t calls, live;

void *__wrap_malloc(size_t n) {
    ++calls;
    void *p = __real_malloc(n);
    if (p) ++live;
    return p;
}

void *__wrap_calloc(size_t n, size_t s) {
    ++calls;
    void *p = __real_calloc(n, s);
    if (p) ++live;
    return p;
}

void __wrap_free(void *p) {
    if (p) { assert(live); --live; }
    __real_free(p);
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct preflight_pool {
    uint32_t link[4];
    uint32_t count[4];
    const char *key[4][16];
    uint32_t nslots;
} preflight_pool;

static uint32_t pf_reg(void *ud, uint32_t link, const char *key) {
    preflight_pool *p = (preflight_pool *)ud;
    uint32_t s = 0;
    while (s < p->nslots && p->link[s] != link) ++s;
    if (s == p->nslots) {
        assert(p->nslots < 4u);
        p->link[p->nslots] = link;
        p->count[p->nslots] = 0;
        ++p->nslots;
    }
    for (uint32_t i = 0; i < p->count[s]; ++i)
        if (strcmp(p->key[s][i], key) == 0) return i;
    assert(p->count[s] < 16u);
    p->key[s][p->count[s]] = key;
    return p->count[s]++;
}

static uint32_t pf_lookup(void *ud, uint32_t link, const char *key) {
    preflight_pool *p = (preflight_pool *)ud;
    for (uint32_t s = 0; s < p->nslots; ++s) {
        if (p->link[s] != link) continue;
        for (uint32_t i = 0; i < p->count[s]; ++i)
            if (strcmp(p->key[s][i], key) == 0) return i;
    }
    return UINT32_MAX;
}

static void primitives(void) {
    const d2r_xc_col cols[] = {
        { "n",      2u, 0u,  0u, 4u, 0u, 0u },
        { "short",  3u, 0u,  4u, 2u, 0u, 0u },
        { "byte",   4u, 0u,  6u, 1u, 0u, 0u },
        { "six",    6u, 0u,  7u, 1u, 0u, 0u },
        { "eight",  8u, 0u,  8u, 4u, 0u, 0u },
        { "code",   9u, 0u, 12u, 4u, 0u, 0u },
        { "text",   1u, 2u, 16u, 3u, 0u, 0u },
        { "bit",   26u, 3u, 19u, 1u, 0u, 0u },
        { "absent",13u, 0u, 20u, 1u, 99u, 0u },
        { NULL,     0u, 0u,  0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema s = { "prim", 21u, cols };
    const char *hdr[] = { "n", "short", "byte", "six", "eight", "code", "text", "bit" };
    const char *r0[] = { "4294967295", "-2", "257", "-1", "42", "ab", "long", "1" };
    const char *r1[] = { "", "", "", "", "", "", "", "" };
    const char *r2[] = { " ", " ", " ", " ", " ", "", "", " " }; /* fold ' ' -> -16 */
    const d2r_xc_row rows[] = { { r0, 8u }, { r1, 8u }, { r2, 8u } };
    const d2r_xc_table t = { &s, hdr, 8u, rows, 3u };
    uint8_t out[128];
    size_t len = 0;

    assert(d2r_xc_compile(&t, NULL, out, sizeof(out), &len) == D2R_XC_OK);
    const uint8_t first[] = {
        255, 255, 255, 255, 254, 255, 1, 255, 42, 0, 0, 0,
        'a', 'b', ' ', ' ', 'l', 'o', 0, 8, 255,
    };
    assert(len == 4u + 3u * 21u && get32(out) == 3u);
    assert(memcmp(out + 4, first, sizeof(first)) == 0);
    /* Blank row: scalars 0, code spaces, absent linker 0xFF. */
    assert(get32(out + 25) == 0u && memcmp(out + 25 + 12, "    ", 4) == 0 && out[25 + 20] == 255u);
    /* Space-fold row: ' ' folds to -16 (0xFFFFFFF0 / 0xF0), bit 3 set. */
    assert(get32(out + 46) == 0xFFFFFFF0u && out[46 + 6] == 0xF0u && out[46 + 19] == 8u);
    assert(calls == 0u && live == 0u);
    puts("PASS: primitive bytes, blank rows, fold parse, missing defaults, zero allocations");
}

static void linkers(void) {
    const d2r_xc_col cols[] = {
        { "a",    17u, 0u,  0u, 2u, 100u, 0u },
        { "str4", 19u, 0u,  2u, 4u, 100u, 0u },
        { "str2", 20u, 0u,  6u, 2u, 100u, 0u },
        { "str1", 21u, 0u,  8u, 1u, 100u, 0u },
        { "code", 10u, 0u,  9u, 4u, 200u, 0u },
        { "ref1", 13u, 0u, 13u, 1u, 200u, 0u },
        { "ref2", 15u, 0u, 14u, 2u, 200u, 0u },
        { "miss", 19u, 0u, 16u, 4u, 999u, 0u },
        { NULL,    0u, 0u,  0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema s = { "link_tbl", 20u, cols };
    const char *hdr[] = { "a", "str4", "str2", "str1", "code", "ref1", "ref2", "miss" };
    const char *r0[] = { "Alpha", "Alpha", "Alpha", "Alpha", "x", "x", "x", "unknown" };
    const d2r_xc_row rows[] = { { r0, 8u } };
    const d2r_xc_table t = { &s, hdr, 8u, rows, 1u };
    uint8_t out[64];
    size_t len = 0;

    for (unsigned i = 0; i < 3u; ++i) {
        preflight_pool pool;
        memset(&pool, 0, sizeof(pool));
        d2r_xc_env env = { &pool, pf_lookup, pf_reg, NULL };
        assert(d2r_xc_compile(&t, &env, out, sizeof(out), &len) == D2R_XC_OK);
        const uint8_t expected[] = {
            0, 0, 0, 0, 0, 0, 0, 0, 0,
            'x', ' ', ' ', ' ', 0, 0, 0,
            255, 255, 255, 255,
        };
        assert(len == 24u && get32(out) == 1u);
        assert(memcmp(out + 4, expected, sizeof(expected)) == 0);
    }
    assert(calls == 0u && live == 0u);
    puts("PASS: linker types, lookup miss, fresh caller-owned state, zero allocations");
}

static void rejections_and_filters(void) {
    const d2r_xc_col ok_cols[] = {
        { "n", 2u, 0u, 0u, 4u, 0u, 0u },
        { NULL, 0u, 0u, 0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema ok_s = { "ok", 4u, ok_cols };
    const char *hdr[] = { "n" };
    const char *e0[] = { "Expansion" };
    const char *e1[] = { "expansion" };
    const char *e2[] = { "ExpansionX" };
    const char *e3[] = { " Expansion" };
    const d2r_xc_row rows[] = { { e0, 1u }, { e1, 1u }, { e2, 1u }, { e3, 1u } };
    const d2r_xc_table t = { &ok_s, hdr, 1u, rows, 4u };
    uint8_t out[64];
    size_t len = 99u;

    /* Exact "Expansion" filtered; near-matches preserved. */
    assert(d2r_xc_record_count(&t) == 3u);
    assert(d2r_xc_compile(&t, NULL, out, sizeof(out), &len) == D2R_XC_OK);
    assert(len == 16u && get32(out) == 3u);

    /* Zero rows compiles to 4-byte count=0. */
    const d2r_xc_table empty = { &ok_s, hdr, 1u, NULL, 0u };
    assert(d2r_xc_compile(&empty, NULL, out, sizeof(out), &len) == D2R_XC_OK);
    assert(len == 4u && get32(out) == 0u);

    /* Truncation, bad args, bad schema. */
    assert(d2r_xc_compile(&empty, NULL, out, 3u, &len) == D2R_XC_ERR_TRUNCATED);
    assert(d2r_xc_compile(NULL, NULL, out, sizeof(out), &len) == D2R_XC_ERR_ARG);
    assert(d2r_xc_compile(&empty, NULL, NULL, sizeof(out), &len) == D2R_XC_ERR_ARG);
    assert(d2r_xc_compile(&empty, NULL, out, sizeof(out), NULL) == D2R_XC_ERR_ARG);
    const d2r_xc_col bad_cols[] = {
        { "n", 2u, 0u, 4u, 4u, 0u, 0u },
        { NULL, 0u, 0u, 0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema bad_s = { "bad", 6u, bad_cols };
    const d2r_xc_table bad_t = { &bad_s, hdr, 1u, NULL, 0u };
    assert(d2r_xc_compile(&bad_t, NULL, out, sizeof(out), &len) == D2R_XC_ERR_SCHEMA);

    /* All 36 built-in schemas are registered and valid. */
    int scount = d2r_xc_schema_count();
    assert(scount == 36);
    for (int i = 0; i < scount; ++i) {
        const d2r_xc_schema *sc = d2r_xc_schema_by_index(i);
        assert(sc != NULL && sc->name != NULL && sc->stride > 0u);
        assert(d2r_xc_schema_by_name(sc->name) == sc);
        const d2r_xc_table zt = { sc, NULL, 0u, NULL, 0u };
        assert(d2r_xc_compile(&zt, NULL, out, sizeof(out), &len) == D2R_XC_OK);
        assert(len == 4u && get32(out) == 0u);
    }
    assert(calls == 0u && live == 0u);
    puts("PASS: Expansion filter, zero rows, bounds/arg/schema rejections, 36 built-in schemas");
}

int main(void) {
    primitives();
    linkers();
    rejections_and_filters();
    assert(calls == 0u && live == 0u);
    puts("PASS: allocation-free d2r_xc_* standalone preflight");
    return 0;
}
