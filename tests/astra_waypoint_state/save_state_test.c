/* Authored v96 bytes: no retail fixture or guest gameplay claim.
 * Pin exact file offsets independently of the production serializer, then
 * check isolated edits preserve every other byte (including unknown bits).
 * See docs/fleet/SAVE_POSITION_ENCODING.md for format facts and limits. */
#include "d2r/d2s.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SAVE_SIZE 814u
static unsigned checks, failures, cases;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL line %d case %u: %s\n", __LINE__, cases, #c); \
    ++failures; } } while (0)

static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

/* Independent checksum oracle: offsets 12..15 are excluded. */
static void seal(uint8_t *b)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < SAVE_SIZE; ++i)
        sum = (sum << 1 | sum >> 31) + ((i >= 12 && i < 16) ? 0 : b[i]);
    put32(b + 12, sum);
}

static void fixture(uint8_t *b)
{
    memset(b, 0, SAVE_SIZE);
    /* Nonzero unrelated header bytes detect collateral writes. */
    for (size_t i = 0; i < 765; ++i) b[i] = (uint8_t)(i * 37 + 11);
    put32(b, 0xAA55AA55u);
    put32(b + 4, 96);
    put32(b + 8, SAVE_SIZE);
    memset(b + 0x14, 0, 16);
    memcpy(b + 0x14, "StateProbe", 10);
    b[0x24] = 0x20; b[0x28] = 0; b[0x2B] = 1;
    put32(b + 0xB3, 0); /* No mercenary item section. */
    memcpy(b + 0x14F, "Woo!\x06\0\0\0\x2a\x01", 10);
    memcpy(b + 0x279, "WS\x01\0\0\0\x50\0", 8);
    for (unsigned d = 0; d < 3; ++d) {
        /* Preserve reserved difficulty bits while changing act/active. */
        b[0xA8 + d] = (uint8_t)(0x38 | d | (d == 0 ? 0x80 : 0));
        b[0x281 + 24*d] = 2; b[0x282 + 24*d] = 1;
        memset(b + 0x283 + 24*d, 0, 5);
        b[0x287 + 24*d] = 0x80; /* unused mask bit must survive */
    }
    b[0x2C9] = 1;
    memcpy(b + 0x2CA, "w4", 2);
    memcpy(b + 765, "gf\xff\x01if", 6); /* empty stats, zero skills */
    memcpy(b + 801, "JM\0\0JM\0\0jfkf\0", 13);
    seal(b);
}

/* Edits act on the parsed representation, compared to a separately edited
 * byte oracle. A second parse proves persistence, not only serialization. */
static void exercise(const uint8_t *base, unsigned kind, unsigned d, unsigned n)
{
    static const unsigned travel[] = {14, 30, 46, 56};
    const d2r_d2s_stat_schema schema = {0};
    uint8_t expected[SAVE_SIZE], output[SAVE_SIZE];
    d2r_d2s_doc doc = {0}, back = {0};
    size_t measured = 0, written = 0;
    int rc;
    ++cases;
    memcpy(expected, base, SAVE_SIZE);
    rc = d2r_d2s_parse(base, SAVE_SIZE, &schema, NULL, 1, &doc);
    CHECK(rc == D2R_D2S_OK);
    if (rc) { d2r_d2s_free(&doc); return; }
    CHECK(!memcmp(doc.hdr.difficulty, base + 0xA8, 3));
    CHECK(!memcmp(doc.hdr.quest, base + 0x159, 288));
    CHECK(!memcmp(doc.hdr.waypoint, base + 0x281, 72));
    if (kind == 1) {
        unsigned byte = 2 + n/8;
        uint8_t bit = (uint8_t)(1u << (n%8));
        doc.hdr.waypoint[d][byte] ^= bit;
        expected[0x283 + 24*d + n/8] ^= bit;
    } else if (kind == 2) {
        for (unsigned i = 0; i < 3; ++i) {
            doc.hdr.difficulty[i] &= 0x7F;
            expected[0xA8 + i] &= 0x7F;
        }
        doc.hdr.difficulty[d] = (uint8_t)((doc.hdr.difficulty[d] & 0x78) | 0x80 | n);
        expected[0xA8 + d] = (uint8_t)((expected[0xA8 + d] & 0x78) | 0x80 | n);
    } else if (kind == 3) {
        /* Both bytes nonzero: catch width/endianness/neighbor corruption.
         * Values are sentinels, not claims about gameplay quest flags. */
        doc.hdr.quest[d][travel[n]] = 0xA5;
        doc.hdr.quest[d][travel[n] + 1] = 0x5A;
        expected[0x159 + 96*d + travel[n]] = 0xA5;
        expected[0x159 + 96*d + travel[n] + 1] = 0x5A;
    }
    seal(expected);
    CHECK(d2r_d2s_measure(&doc, &schema, &measured) == D2R_D2S_OK);
    CHECK(measured == SAVE_SIZE);
    rc = d2r_d2s_save(&doc, &schema, output, sizeof(output), &written);
    CHECK(rc == D2R_D2S_OK);
    if (!rc) {
        CHECK(written == SAVE_SIZE);
        CHECK(d2r_d2s_fix_checksum(output, written) == D2R_D2S_OK);
        CHECK(!memcmp(output, expected, SAVE_SIZE));
        CHECK(d2r_d2s_verify(output, written) == D2R_D2S_OK);
        rc = d2r_d2s_parse(output, written, &schema, NULL, 1, &back);
        CHECK(rc == D2R_D2S_OK);
        if (!rc) {
            CHECK(!memcmp(back.hdr.difficulty, expected + 0xA8, 3));
            CHECK(!memcmp(back.hdr.quest, expected + 0x159, 288));
            CHECK(!memcmp(back.hdr.waypoint, expected + 0x281, 72));
        }
    }
    d2r_d2s_free(&back);
    d2r_d2s_free(&doc);
}

int main(void)
{
    uint8_t base[SAVE_SIZE];
    fixture(base);
    exercise(base, 0, 0, 0);
    for (unsigned d = 0; d < 3; ++d) {
        for (unsigned bit = 0; bit < 39; ++bit) {
            exercise(base, 1, d, bit); /* activate */
            base[0x283 + 24*d + bit/8] ^= (uint8_t)(1u << (bit%8));
            seal(base);
            exercise(base, 1, d, bit); /* deactivate, retaining other bits */
        }
        for (unsigned act = 0; act < 5; ++act) exercise(base, 2, d, act);
        for (unsigned gate = 0; gate < 4; ++gate) exercise(base, 3, d, gate);
    }
    printf("save_state_test: %u cases, %u checks, %u failures (synthetic only)\n",
           cases, checks, failures);
    return failures ? 1 : 0;
}
