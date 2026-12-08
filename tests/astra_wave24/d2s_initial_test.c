/* Authored fixtures only. No private game bytes are embedded. */
#include "d2r/d2s_initial.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "line %d: %s\n", __LINE__, #x); } } while (0)

/* Independent arithmetic checksum: widened doubling, carry, modulo. */
static uint32_t reference_sum(const uint8_t *p, size_t n)
{
    uint64_t value = 0;
    for (size_t i = 0; i < n; ++i) {
        uint64_t doubled = value * 2;
        value = (doubled % UINT64_C(4294967296) +
                 doubled / UINT64_C(4294967296) +
                 ((i >= 12 && i < 16) ? 0 : p[i])) % UINT64_C(4294967296);
    }
    return (uint32_t)value;
}

static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

static void seal(uint8_t *p, size_t n)
{
    put32(p + 8, (uint32_t)n);
    put32(p + 12, reference_sum(p, n));
}

static void fixture(uint8_t *p, size_t n)
{
    memset(p, 0, n);
    put32(p, 0xAA55AA55u);
    put32(p + 4, 96);
    memcpy(p + 20, "InitialTest", 11);
    p[36] = 0x21; p[40] = 6; p[43] = 1;
    seal(p, n);
}

static void error(const uint8_t *p, size_t n, int expected)
{
    d2r_d2s_initial_info out, zero;
    memset(&zero, 0, sizeof(zero));
    memset(&out, 0xCC, sizeof(out));
    CHECK(d2r_d2s_initial_inspect(p, n, &out) == expected);
    CHECK(memcmp(&out, &zero, sizeof(out)) == 0);
}

int main(void)
{
    uint8_t b[800], before[800];
    d2r_d2s_initial_info out;
    d2r_d2s_doc doc;
    fixture(b, sizeof(b));
    error(NULL, 0, D2R_D2S_ERR_ARG);
    error(NULL, 335, D2R_D2S_ERR_ARG);
    CHECK(d2r_d2s_initial_inspect(b, 335, NULL) == D2R_D2S_ERR_ARG);
    for (size_t n = 0; n < 335; ++n) {
        uint8_t *small = malloc(n ? n : 1);
        CHECK(small != NULL);
        if (!small) return 2;
        memcpy(small, b, n);
        error(small, n, D2R_D2S_ERR_TRUNCATED);
        free(small);
    }
    /* Every length boundary, with independently resealed exact allocations. */
    for (size_t n = 335; n <= sizeof(b); ++n) {
        uint8_t *exact = malloc(n);
        CHECK(exact != NULL);
        if (!exact) return 2;
        fixture(exact, n);
        memcpy(before, exact, n);
        CHECK(d2r_d2s_initial_inspect(exact, n, &out) == D2R_D2S_OK);
        CHECK(out.version == 96 && out.file_size == n);
        CHECK(out.checksum == reference_sum(exact, n));
        CHECK(strcmp(out.name, "InitialTest") == 0);
        CHECK(out.cls == 6 && out.level == 1 && out.status == 0x21);
        CHECK(out.truncated == (n < 765));
        CHECK(out.state == (n == 335 ? D2R_D2S_INITIAL_INCOMPLETE :
              n < 765 ? D2R_D2S_INITIAL_TRUNCATED_HEADER :
                        D2R_D2S_INITIAL_BODY_UNCHECKED));
        CHECK(memcmp(before, exact, n) == 0);
        free(exact);
    }
    fixture(b, 335);
    CHECK(reference_sum(b, 335) == UINT32_C(0xd5e5396a));
    CHECK(d2r_d2s_checksum(b, 335) == UINT32_C(0xd5e5396a));
#if SIZE_MAX > UINT32_MAX
    error(b, (size_t)UINT32_MAX + 1, D2R_D2S_ERR_SIZE);
#endif
    CHECK(d2r_d2s_verify(b, 335) == D2R_D2S_ERR_ARG);
    for (int strict = 0; strict <= 1; ++strict) {
        CHECK(d2r_d2s_parse(b, 335, NULL, NULL, strict, &doc) == D2R_D2S_ERR_ARG);
        d2r_d2s_free(&doc);
    }
    fixture(b, 765);
    CHECK(d2r_d2s_initial_inspect(b, 765, &out) == D2R_D2S_OK);
    CHECK(out.state == D2R_D2S_INITIAL_BODY_UNCHECKED);
    CHECK(d2r_d2s_parse(b, 765, NULL, NULL, 1, &doc) == D2R_D2S_ERR_MAGIC);
    d2r_d2s_free(&doc);
    fixture(b, 335);
    b[0] ^= 1; error(b, 335, D2R_D2S_ERR_MAGIC); b[0] ^= 1;
    put32(b + 4, 97); error(b, 335, D2R_D2S_ERR_VERSION); put32(b + 4, 96);
    put32(b + 8, 334); error(b, 335, D2R_D2S_ERR_SIZE);
    put32(b + 8, 336); error(b, 335, D2R_D2S_ERR_SIZE); seal(b, 335);
    /* Changing any byte must fail; includes checksum and last byte. */
    for (size_t i = 0; i < 335; ++i) {
        b[i] ^= 0x80;
        CHECK(d2r_d2s_initial_inspect(b, 335, &out) != D2R_D2S_OK);
        CHECK(out.state == D2R_D2S_INITIAL_NONE);
        b[i] ^= 0x80;
    }
    memset(b + 20, 'Z', 16); b[36] = 0xFF; b[40] = 0xFF; b[43] = 0;
    seal(b, 335);
    CHECK(d2r_d2s_initial_inspect(b, 335, &out) == D2R_D2S_OK);
    CHECK(out.name[16] == 0 && memcmp(out.name, b + 20, 16) == 0);
    CHECK(out.status == 0xFF && out.cls == 0xFF && out.level == 0);
    b[21] = 0; seal(b, 335);
    CHECK(d2r_d2s_initial_inspect(b, 335, &out) == D2R_D2S_OK);
    CHECK(memcmp(out.name, b + 20, 16) == 0);
    printf("d2s_initial_test: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
