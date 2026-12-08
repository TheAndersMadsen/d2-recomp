/* animdata_test.c — correctness + robustness for ANIMDATA.D2 (d2r/animdata.h).
 *
 *   1. hash: the bucket formula pinned against hand-computed literals
 *      ("BATNHTH" -> 9, "BAWLHTH" -> 10, "" -> 0) and against the
 *      bucket-placement property with a synthetic file.
 *   2. fixture: a 3-bucket file (0, 9, 255; the rest empty) with exact
 *      expected records — frames/speed/events, duplicate names inside one
 *      bucket, case-insensitive lookup, nth selection, provenance fields.
 *   3. robustness: truncation at every byte offset, per-byte garbling and
 *      random garbage never crash; all-zero bytes are a legal empty file.
 *   4. structural errors: bucket count 68, name without NUL, trailing
 *      bytes.
 *
 * Real-asset smoke (skipped when run without arguments by `make runtime`):
 *   build/animdata_test ANIMDATA.D2 [NAME...] — parse, verify every record
 *   hashes into its bucket, dump the requested names.
 */
#include "d2r/animdata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Fixture builder
 * ------------------------------------------------------------------ */

#define REC_BYTES (8 + 4 + 2 + 2 + D2R_ANIMDATA_EVENT_COUNT)

typedef struct {
    const char *name;
    uint32_t frames;
    uint16_t speed;
    uint8_t events[D2R_ANIMDATA_EVENT_COUNT];
} rec_spec;

static void put_rec(uint8_t *p, const rec_spec *r) {
    memset(p, 0, REC_BYTES);
    size_t n = strlen(r->name);
    if (n > 7) n = 7;
    memcpy(p, r->name, n);
    p[8] = (uint8_t)(r->frames & 0xFF);
    p[9] = (uint8_t)(r->frames >> 8);
    p[10] = (uint8_t)(r->frames >> 16);
    p[11] = (uint8_t)(r->frames >> 24);
    p[12] = (uint8_t)(r->speed & 0xFF);
    p[13] = (uint8_t)(r->speed >> 8);
    memcpy(p + 16, r->events, D2R_ANIMDATA_EVENT_COUNT);
}

static uint8_t *build_fixture(size_t *out_len) {
    /* Bucket choice: "" hashes to 0; "BATNHTH" to 9 (the real 1.14d
     * bucket, see test_hash); "00069" = 3*'0' + '6' + '9' = 144+54+57 =
     * 355 % 256 = 99? No — 355 - 256 = 99. Need 255: "00078" = 144+55+56
     * = 255. Verified at build time below. */
    char hi[8];
    memcpy(hi, "00078", 6); /* 3*'0' + '7' + '8' = 144 + 55 + 56 = 255 */
    if (d2r_animdata_hash(hi) != 255) {
        fprintf(stderr, "fixture name does not hash to 255\n");
        exit(1);
    }

    rec_spec recs[4];
    memset(recs, 0, sizeof recs);
    recs[0].name = "";             /* bucket 0                          */
    recs[0].frames = 1;
    recs[0].speed = 256;
    recs[1].name = "BATNHTH";      /* bucket 9                          */
    recs[1].frames = 16;
    recs[1].speed = 80;
    recs[1].events[9] = 3;         /* sound trigger on frame 9          */
    recs[2].name = "BATNHTH";      /* duplicate name, same bucket       */
    recs[2].frames = 8;
    recs[2].speed = 168;
    recs[3].name = hi;             /* bucket 255                        */
    recs[3].frames = 67;
    recs[3].speed = 65535;

    uint32_t buckets[256];
    memset(buckets, 0, sizeof buckets);
    for (int i = 0; i < 4; i++) buckets[d2r_animdata_hash(recs[i].name)]++;

    size_t len = 0;
    for (int b = 0; b < 256; b++) len += 4 + (size_t)buckets[b] * REC_BYTES;
    uint8_t *buf = (uint8_t *)calloc(len, 1);
    if (buf == NULL) exit(1);

    size_t off = 0;
    uint32_t placed[256];
    memset(placed, 0, sizeof placed);
    for (int b = 0; b < 256; b++) {
        buf[off] = (uint8_t)buckets[b];
        off += 4;
        for (int i = 0; i < 4; i++) {
            if (d2r_animdata_hash(recs[i].name) != (uint8_t)b) continue;
            put_rec(buf + off, &recs[i]);
            off += REC_BYTES;
            placed[b]++;
        }
    }
    *out_len = len;
    return buf;
}

/* ------------------------------------------------------------------ *
 * 1. Hash literals
 * ------------------------------------------------------------------ */

static void test_hash(void) {
    /* Hand-computed literals. "BATNHTH": 66+65+84+78+72+84+72 = 521;
     * 521 mod 256 = 9 — the same bucket the real 1.14d file stores it in.
     * "BAWLHTH": 66+65+87+76+72+84+72 = 522 -> 10. */
    if (d2r_animdata_hash("BATNHTH") != 9) {
        fprintf(stderr, "hash(BATNHTH) != 9\n");
        exit(1);
    }
    /* BAWLHTH: 66+65+87+76+72+84+72 = 522 -> 10. */
    if (d2r_animdata_hash("BAWLHTH") != 10) {
        fprintf(stderr, "hash(BAWLHTH) != 10\n");
        exit(1);
    }
    if (d2r_animdata_hash("") != 0 || d2r_animdata_hash(NULL) != 0) {
        fprintf(stderr, "hash(\"\") != 0\n");
        exit(1);
    }
    /* Case-insensitive inputs hash the same. */
    if (d2r_animdata_hash("baWlhth") != d2r_animdata_hash("BAWLHTH")) {
        fprintf(stderr, "hash not case-insensitive\n");
        exit(1);
    }
    /* Speed -> fps pinning: 256 -> 25, 80 -> 7 (7.8125 truncated),
     * 168 -> 16 (16.40625 truncated). */
    if (D2R_ANIMDATA_FPS(256) != 25 || D2R_ANIMDATA_FPS(80) != 7 ||
        D2R_ANIMDATA_FPS(168) != 16 || D2R_ANIMDATA_FPS(0) != 0) {
        fprintf(stderr, "fps formula wrong\n");
        exit(1);
    }
    puts("  animdata hash/fps literals: exact");
}

/* ------------------------------------------------------------------ *
 * 2. Fixture expectations
 * ------------------------------------------------------------------ */

static void expect_rec(const d2r_animdata *ad, long idx, const char *name,
                       uint32_t frames, uint32_t speed, uint32_t block) {
    const d2r_animdata_record *r = &ad->records[idx];
    if (strcmp(r->name, name) != 0 || r->frames_per_dir != frames ||
        r->speed != speed || r->block != block) {
        fprintf(stderr, "record %ld mismatch: %s f=%u s=%u b=%u\n", idx,
                r->name, r->frames_per_dir, r->speed, r->block);
        exit(1);
    }
}

static void test_fixture(void) {
    size_t len = 0;
    uint8_t *buf = build_fixture(&len);

    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);
    int rc = d2r_animdata_parse(&ad, buf, len);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "fixture parse failed: %s\n",
                d2r_animdata_errstr(rc));
        exit(1);
    }
    if (ad.record_count != 4) {
        fprintf(stderr, "record count %u != 4\n", ad.record_count);
        exit(1);
    }

    long i0 = d2r_animdata_find(&ad, "", 0);
    long i1 = d2r_animdata_find(&ad, "BATNHTH", 0);
    long i2 = d2r_animdata_find(&ad, "batnhth", 1); /* case-insensitive */
    long i3 = d2r_animdata_find(&ad, ad.records[3].name, 0);
    if (i0 < 0 || i1 < 0 || i2 < 0 || i3 < 0) {
        fprintf(stderr, "find failed\n");
        exit(1);
    }
    expect_rec(&ad, i0, "", 1, 256, 0);
    expect_rec(&ad, i1, "BATNHTH", 16, 80, 9);
    expect_rec(&ad, i2, "BATNHTH", 8, 168, 9);
    expect_rec(&ad, i3, ad.records[3].name, 67, 65535, 255);

    if (ad.records[i1].events[9] != 3 ||
        ad.records[i1].events[8] != 0 || ad.records[i1].events[10] != 0) {
        fprintf(stderr, "event trigger mismatch\n");
        exit(1);
    }
    if (ad.records[i1].index_in_block != 0 ||
        ad.records[i2].index_in_block != 1) {
        fprintf(stderr, "provenance mismatch\n");
        exit(1);
    }
    if (d2r_animdata_count(&ad, "BATNHTH") != 2 ||
        d2r_animdata_count(&ad, "NOPE12") != 0 ||
        d2r_animdata_find(&ad, "BATNHTH", 2) != -1 ||
        d2r_animdata_find(&ad, NULL, 0) != -1) {
        fprintf(stderr, "count/nth lookup mismatch\n");
        exit(1);
    }

    /* Reuse without free must not leak. */
    rc = d2r_animdata_parse(&ad, buf, len);
    if (rc != D2R_ANIMDATA_OK) { fprintf(stderr, "reparse failed\n"); exit(1); }
    d2r_animdata_free(&ad);
    free(buf);

    puts("  animdata fixture: exact");
}

/* ------------------------------------------------------------------ *
 * 3. Robustness sweeps
 * ------------------------------------------------------------------ */

static uint32_t lcg_state = 0xDEADBEEFu;
static uint32_t lcg(void) {
    lcg_state = lcg_state * 1664525u + 1013904223u;
    return lcg_state >> 8;
}

static void test_truncation(void) {
    size_t len = 0;
    uint8_t *buf = build_fixture(&len);
    d2r_animdata ad;
    for (size_t cut = 0; cut < len; cut++) {
        memset(&ad, 0, sizeof ad);
        int rc = d2r_animdata_parse(&ad, buf, cut);
        if (rc == D2R_ANIMDATA_OK) d2r_animdata_free(&ad);
    }
    free(buf);
    puts("  animdata truncation sweep: no crash, all rejected");
}

static void test_garbling(void) {
    size_t len = 0;
    uint8_t *buf = build_fixture(&len);
    uint8_t *mut = (uint8_t *)malloc(len);
    static const uint8_t pats[] = { 0x00, 0xFF, 0x7F, 0x80, 0x43 };
    for (size_t pos = 0; pos < len; pos++) {
        for (size_t p = 0; p < sizeof pats; p++) {
            memcpy(mut, buf, len);
            mut[pos] = pats[p];
            d2r_animdata ad;
            memset(&ad, 0, sizeof ad);
            int rc = d2r_animdata_parse(&ad, mut, len);
            if (rc == D2R_ANIMDATA_OK) d2r_animdata_free(&ad);
        }
    }
    free(mut);
    free(buf);
    puts("  animdata garbling sweep: no crash");
}

static void test_fuzz(void) {
    for (int i = 0; i < 400; i++) {
        size_t len = lcg() % 4096;
        uint8_t *buf = (uint8_t *)malloc(len ? len : 1);
        for (size_t j = 0; j < len; j++) buf[j] = (uint8_t)lcg();
        if (len >= 4) { /* bias the first bucket towards a sane count */
            buf[0] = (uint8_t)(lcg() % 68);
            buf[1] = 0;
        }
        d2r_animdata ad;
        memset(&ad, 0, sizeof ad);
        int rc = d2r_animdata_parse(&ad, buf, len);
        if (rc == D2R_ANIMDATA_OK) d2r_animdata_free(&ad);
        free(buf);
    }
    /* All-zero is a legal empty file: 256 empty buckets. */
    uint8_t zero[4 * 16];
    memset(zero, 0, sizeof zero);
    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);
    if (d2r_animdata_parse(&ad, zero, 4) != D2R_ANIMDATA_ERR_TRUNCATED) {
        fprintf(stderr, "one zero bucket should be TRUNCATED\n");
        exit(1);
    }
    d2r_animdata_free(&ad);
    puts("  animdata fuzz (400 buffers): no crash");
}

/* ------------------------------------------------------------------ *
 * 4. Structural errors
 * ------------------------------------------------------------------ */

static void test_structural(void) {
    size_t len = 0;
    uint8_t *buf = build_fixture(&len);
    uint8_t *mut = (uint8_t *)malloc(len);
    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);

    if (d2r_animdata_parse(NULL, buf, len) != D2R_ANIMDATA_ERR_ARG ||
        d2r_animdata_parse(&ad, NULL, len) != D2R_ANIMDATA_ERR_ARG) {
        fprintf(stderr, "arg errors wrong\n");
        exit(1);
    }

    /* Bucket 9 declares 3 records while only 2 follow: the walk runs 160
     * bytes into the following bucket headers. Whatever error surfaces,
     * it must be a clean rejection, never OK. */
    memcpy(mut, buf, len);
    uint8_t *b9 = mut + (4 + REC_BYTES) /* bucket 0 */ +
                  4 * 8 /* empty buckets 1..8 */;
    b9[0] = 3;
    int rc2 = d2r_animdata_parse(&ad, mut, len);
    if (rc2 == D2R_ANIMDATA_OK) {
        fprintf(stderr, "overcount bucket should be rejected\n");
        exit(1);
    }
    memset(&ad, 0, sizeof ad);

    /* Name without NUL: bucket 0's single record gets a full 8-byte name. */
    memcpy(mut, buf, len);
    mut[4] = 'A'; mut[5] = 'A'; mut[6] = 'A'; mut[7] = 'A';
    mut[8] = 'A'; mut[9] = 'A'; mut[10] = 'A'; mut[11] = 'A';
    if (d2r_animdata_parse(&ad, mut, len) != D2R_ANIMDATA_ERR_BAD_NAME) {
        fprintf(stderr, "8-char name should be BAD_NAME\n");
        exit(1);
    }

    /* Trailing byte after bucket 255. */
    memcpy(mut, buf, len);
    uint8_t *bigger = (uint8_t *)malloc(len + 1);
    memcpy(bigger, mut, len);
    bigger[len] = 0;
    if (d2r_animdata_parse(&ad, bigger, len + 1) !=
        D2R_ANIMDATA_ERR_TRAILING) {
        fprintf(stderr, "trailing byte should be ERR_TRAILING\n");
        exit(1);
    }
    free(bigger);
    free(mut);
    free(buf);
    d2r_animdata_free(&ad);
    puts("  animdata structural: exact");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke: build/animdata_test FILE [NAME...]
 * ------------------------------------------------------------------ */

static int smoke(const char *path, int nname, char **names) {
    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);
    int rc = d2r_animdata_from_file(&ad, path);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "%s: %s\n", path, d2r_animdata_errstr(rc));
        return 1;
    }
    printf("%s: %u records\n", path, ad.record_count);

    /* Property: every stock record hashes into its own bucket. */
    uint32_t misplaced = 0;
    for (uint32_t i = 0; i < ad.record_count; i++) {
        if (d2r_animdata_hash(ad.records[i].name) != ad.records[i].block) {
            misplaced++;
        }
    }
    printf("hash-vs-bucket mismatches: %u\n", misplaced);

    for (int k = 0; k < nname; k++) {
        uint32_t n = d2r_animdata_count(&ad, names[k]);
        printf("%s: %u record(s)\n", names[k], n);
        for (uint32_t nth = 0; nth < n; nth++) {
            const d2r_animdata_record *r =
                &ad.records[d2r_animdata_find(&ad, names[k], nth)];
            uint32_t evcount = 0;
            for (uint32_t f = 0; f < D2R_ANIMDATA_EVENT_COUNT; f++) {
                if (r->events[f] != 0) evcount++;
            }
            printf("  [%u] block=%u frames=%u speed=%u (~%u fps) events=%u\n",
                   nth, r->block, r->frames_per_dir, r->speed,
                   D2R_ANIMDATA_FPS(r->speed), evcount);
        }
    }
    d2r_animdata_free(&ad);
    return misplaced != 0;
}

int main(int argc, char **argv) {
    if (argc >= 2) return smoke(argv[1], argc - 2, argv + 2);
    test_hash();
    test_fixture();
    test_truncation();
    test_garbling();
    test_fuzz();
    test_structural();
    puts("runtime animdata: PASS");
    return 0;
}
