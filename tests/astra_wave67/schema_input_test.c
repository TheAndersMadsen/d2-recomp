#include "d2r/excel_schema_input.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at, allocations;
void *__real_calloc(size_t, size_t);
void *__wrap_calloc(size_t n, size_t size) {
    if (fail_at && ++allocations == fail_at) return NULL;
    return __real_calloc(n, size);
}
static void put(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; ++i) { p[i] = (uint8_t)x; x >>= 8; }
}
static void record(uint8_t *p, uint32_t name, uint32_t type,
                   uint32_t aux, uint32_t off, uint32_t link) {
    put(p, name); put(p + 4, type); put(p + 8, aux);
    put(p + 12, off); put(p + 16, link);
}
static void zero(const d2r_excel_schema_input *o) {
    assert(!o->schema.columns && !o->schema.column_count && !o->schema.stride);
    assert(!o->owned_columns && !o->owned_names);
}
static void rejected(const d2r_excel_schema_arena *a, uint32_t p,
                     uint32_t stride, int status) {
    d2r_excel_schema_input o;
    memset(&o, 0xa5, sizeof(o));
    assert(d2r_excel_schema_to_input(a, p, stride, &o) == status);
    zero(&o);
    d2r_excel_schema_input_free(&o);
    zero(&o);
}
static void fixture(uint8_t *b, uint32_t base) {
    memset(b, 0, 128);
    record(b + 1, base + 81, 2, 0, 0, UINT32_C(0xfedcba98));
    record(b + 21, base + 87, 4, 0, 4, 0);
    record(b + 41, base + 89, 0, 0, 0, 0);
    memcpy(b + 81, "value\0x\0end", 12);
}
static void basic(void) {
    uint8_t b[128], before[128];
    uint32_t base = 0x12340000;
    fixture(b, base); memcpy(before, b, sizeof(b));
    d2r_excel_schema_arena a = {b, sizeof(b), base};
    d2r_excel_schema_input o = {0};
    assert(d2r_excel_schema_to_input(&a, base + 1, 5, &o) == 0);
    assert(!memcmp(b, before, sizeof(b)));
    assert(o.schema.column_count == 2 && o.schema.stride == 5);
    assert(o.schema.columns == o.owned_columns);
    assert(!strcmp(o.schema.columns[0].name, "value"));
    assert(o.schema.columns[0].link == UINT32_C(0xfedcba98));
    assert(o.schema.columns[1].offset == 4);
    memset(b, 0xdd, sizeof(b)); /* host result no longer borrows any input */
    const char txt[] = "x\tvalue\n7\t305419896\n";
    const uint8_t expected[] = {1, 0, 0, 0, 0x78, 0x56, 0x34, 0x12, 7};
    d2r_excel_bin bin = {0};
    assert(d2r_excel_compile_source_order(&o.schema, txt, sizeof(txt)-1,
                                         NULL, &bin, NULL) == 0);
    assert(bin.count == 1 && bin.size == sizeof(expected));
    assert(!memcmp(bin.data, expected, sizeof(expected)));
    d2r_excel_bin_free(&bin);
    d2r_excel_schema_input_free(&o); zero(&o);
    d2r_excel_schema_input_free(&o); zero(&o);
    d2r_excel_schema_input_free(NULL);

    fixture(b, base);
    for (int n = 1; n <= 2; ++n) {
        fail_at = n; allocations = 0;
        rejected(&a, base + 1, 5, D2R_EXCEL_MEMORY);
    }
    fail_at = 0;
    assert(!memcmp(b, before, sizeof(b)));
    puts("PASS: owned copies, immutable input, LE operands, opaque link, authored compiler bytes, allocation failures/release");
}
static void malformed(void) {
    uint8_t b[128]; uint32_t base = 0x1000;
    fixture(b, base);
    d2r_excel_schema_arena a = {b, sizeof(b), base};
    /* Every insufficient prefix, including partial terminator and its name. */
    for (size_t n = 1; n < 93; ++n) {
        a.size = n;
        rejected(&a, base + 1, 5, D2R_EXCEL_FORMAT);
    }
    a.size = sizeof(b);
    rejected(&a, base - 1, 5, D2R_EXCEL_FORMAT);
    rejected(&a, base + 128, 5, D2R_EXCEL_FORMAT);
    rejected(&a, UINT32_MAX, 5, D2R_EXCEL_FORMAT);
    for (unsigned field = 0; field < 5; ++field) {
        fixture(b, base);
        put(b + 41 + field * 4, UINT32_MAX);
        rejected(&a, base + 1, 5, D2R_EXCEL_FORMAT);
    }
    fixture(b, base); b[89] = 'E';
    rejected(&a, base + 1, 5, D2R_EXCEL_FORMAT);
    fixture(b, base); b[81] = 0;
    rejected(&a, base + 1, 5, D2R_EXCEL_FORMAT);
    fixture(b, base); memset(b + 81, 'a', sizeof(b) - 81);
    rejected(&a, base + 1, 5, D2R_EXCEL_FORMAT);
    fixture(b, base); put(b + 1, base - 1);
    rejected(&a, base + 1, 5, D2R_EXCEL_FORMAT);
    put(b + 1, base + 128);
    rejected(&a, base + 1, 5, D2R_EXCEL_FORMAT);
    rejected(NULL, 0, 1, D2R_EXCEL_ARGUMENT);
    rejected(&a, base + 1, 0, D2R_EXCEL_ARGUMENT);
    assert(d2r_excel_schema_to_input(&a, base, 1, NULL) == D2R_EXCEL_ARGUMENT);
    a.data = NULL; rejected(&a, base, 1, D2R_EXCEL_ARGUMENT); a.data = b;
    a.size = 0; rejected(&a, base, 1, D2R_EXCEL_ARGUMENT);
    a.size = SIZE_MAX; rejected(&a, base, 1, D2R_EXCEL_ARGUMENT);
    a.size = 129; a.guest_base = UINT32_MAX - 127;
    rejected(&a, a.guest_base + 1, 5, D2R_EXCEL_ARGUMENT);
    a.size = 128; fixture(b, a.guest_base);
    d2r_excel_schema_input o = {0};
    assert(d2r_excel_schema_to_input(&a, a.guest_base + 1, 5, &o) == 0);
    d2r_excel_schema_input_free(&o);
    put(b + 1, 0); /* wrapped name, not a pointer into the high arena */
    rejected(&a, a.guest_base + 1, 5, D2R_EXCEL_FORMAT);
    rejected(&a, UINT32_MAX - 5, 5, D2R_EXCEL_FORMAT);
    a.guest_base = 0; fixture(b, 0);
    memcpy(b, "end", 4); record(b + 20, 0, 0, 0, 0, 0);
    assert(d2r_excel_schema_to_input(&a, 20, 1, &o) == 0);
    assert(o.schema.column_count == 0);
    d2r_excel_schema_input_free(&o);
    puts("PASS: truncated prefixes, terminal shape, empty/unterminated names, argument/bounds/guest overflow, empty schema");
}
static void policy(void) {
    uint8_t b[128]; fixture(b, 0);
    d2r_excel_schema_arena a = {b, sizeof(b), 0};
    d2r_excel_schema_input o = {0}; d2r_excel_bin bin = {0};
    const char txt[] = "value\tx\n1\t2\n";
    put(b + 5, UINT32_MAX); put(b + 9, UINT32_MAX);
    put(b + 13, UINT32_MAX);
    assert(d2r_excel_schema_to_input(&a, 1, 5, &o) == 0);
    assert(o.schema.columns[0].type == UINT32_MAX);
    assert(o.schema.columns[0].auxiliary == UINT32_MAX);
    assert(o.schema.columns[0].offset == UINT32_MAX);
    assert(d2r_excel_compile_source_order(&o.schema, txt, sizeof(txt)-1,
                    NULL, &bin, NULL) == D2R_EXCEL_UNSUPPORTED);
    assert(!bin.data); d2r_excel_schema_input_free(&o);
    fixture(b, 0); put(b + 13, UINT32_MAX);
    assert(d2r_excel_schema_to_input(&a, 1, 5, &o) == 0);
    assert(d2r_excel_compile_source_order(&o.schema, txt, sizeof(txt)-1,
                    NULL, &bin, NULL) == D2R_EXCEL_SCHEMA);
    assert(!bin.data); d2r_excel_schema_input_free(&o);
    /* Names are copied literally and may alias the same guest bytes. */
    fixture(b, 0); put(b + 21, 81);
    assert(d2r_excel_schema_to_input(&a, 1, UINT32_MAX, &o) == 0);
    assert(!strcmp(o.schema.columns[0].name, o.schema.columns[1].name));
    assert(o.schema.columns[0].name != o.schema.columns[1].name);
    assert(o.schema.stride == UINT32_MAX);
    d2r_excel_schema_input_free(&o);
    puts("PASS: unsupported types and destination widths remain compiler policy; repeated names copied independently");
}
static void limits(void) {
    uint8_t b[20000]; memset(b, 0, sizeof(b));
    d2r_excel_schema_arena a = {b, sizeof(b), 0};
    d2r_excel_schema_input o = {0};
    memcpy(b + 19000, "x\0end", 6);
    for (unsigned n = 0; n <= D2R_EXCEL_SCHEMA_MAX_COLUMNS; ++n)
        record(b + n * 20, 19000, 4, 0, 0, 0);
    record(b + D2R_EXCEL_SCHEMA_MAX_COLUMNS * 20, 19002, 0, 0, 0, 0);
    assert(d2r_excel_schema_to_input(&a, 0, 1, &o) == 0);
    assert(o.schema.column_count == D2R_EXCEL_SCHEMA_MAX_COLUMNS);
    d2r_excel_schema_input_free(&o);
    put(b + D2R_EXCEL_SCHEMA_MAX_COLUMNS * 20 + 4, 4);
    rejected(&a, 0, 1, D2R_EXCEL_FORMAT);
    record(b, 100, 4, 0, 0, 0); record(b + 20, 19002, 0, 0, 0, 0);
    memset(b + 100, 'a', D2R_EXCEL_SCHEMA_MAX_NAME); b[355] = 0;
    assert(d2r_excel_schema_to_input(&a, 0, 1, &o) == 0);
    assert(strlen(o.schema.columns[0].name) == D2R_EXCEL_SCHEMA_MAX_NAME);
    d2r_excel_schema_input_free(&o);
    b[355] = 'a'; b[356] = 0;
    rejected(&a, 0, 1, D2R_EXCEL_FORMAT);
    /* Exact charged budget: 65 descriptors + 64 names + terminal name. */
    size_t remain = D2R_EXCEL_SCHEMA_MAX_BYTES - 65 * 20 - 4;
    size_t pos = 2000;
    for (unsigned i = 0; i < 64; ++i) {
        size_t bytes = remain - (63 - i) * 2;
        if (bytes > 256) bytes = 256;
        record(b + i * 20, (uint32_t)pos, 4, 0, 0, 0);
        memset(b + pos, 'x', bytes - 1); b[pos + bytes - 1] = 0;
        pos += bytes; remain -= bytes;
    }
    assert(remain == 0);
    record(b + 64 * 20, (uint32_t)pos, 0, 0, 0, 0);
    memcpy(b + pos, "end", 4);
    assert(d2r_excel_schema_to_input(&a, 0, 1, &o) == 0);
    assert(o.schema.column_count == 64);
    d2r_excel_schema_input_free(&o);
    /* Lengthen final nonterminal name by one without disturbing terminal. */
    memcpy(b + pos + 10, "xx", 3); put(b + 63 * 20, (uint32_t)pos + 10);
    rejected(&a, 0, 1, D2R_EXCEL_FORMAT);
    puts("PASS: exact descriptor/name/charged-byte limits and cap+1 rejection");
}
int main(void) {
    basic(); malformed(); policy(); limits();
    return 0;
}
