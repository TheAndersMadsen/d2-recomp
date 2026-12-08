/* d2r/tbl_test.c — authored-fixture tests for the string-TBL reader.
 *
 * Every fixture is BUILT here by an in-test writer (bit-exact per
 * docs/research/formats.md §6) — no Blizzard bytes: real .tbl string
 * table bytes are not embedded here. Coverage: empty table, N-string
 * table (hit/miss/lengths/record numbers), a genuine ELF-style collision
 * pair (found by birthday search, hardcoded with the expected hash),
 * duplicate keys (first wins), stored-hash mismatch (ignored),
 * inactive nodes (skipped by lookup/iteration/count), unnamed "x"/"X"
 * keys via "#N" addressing (incl. garbage/overflow N), raw hand-built
 * probe fixtures (wrap-around hit, probe-budget exhaustion, zero
 * budget), header field round-trips (CRC exposed as opaque metadata,
 * FileSize mismatch tolerated), NULL-argument handling, truncation at
 * every byte offset, and a per-byte garble sweep. The priv/game/1.14d
 * D2.LNG evidence file is characterized read-only (facts only) when
 * present, SKIP otherwise.
 */
#include "d2r/tbl.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static unsigned checks;
static unsigned failed;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            failed++;                                                     \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
        } else {                                                          \
            checks++;                                                     \
        }                                                                 \
    } while (0)

#define CHECK_STR(got, want)                                              \
    do {                                                                  \
        const char *g_ = (got);                                           \
        CHECK(g_ != NULL && strcmp(g_, (want)) == 0);                     \
    } while (0)

static void rc_no_crash(const uint8_t *b, size_t len);

/* ------------------------------------------------------------------ *
 * Fixture writer
 * ------------------------------------------------------------------ */

#define MAX_STRINGS 16
#define BLOB_CAP    8192

typedef struct {
    const char *key;
    const char *value;
} kv;

static void tw_u16(uint8_t *b, size_t off, uint16_t v) {
    b[off] = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)(v >> 8);
}

static void tw_u32(uint8_t *b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)((v >> 8) & 0xff);
    b[off + 2] = (uint8_t)((v >> 16) & 0xff);
    b[off + 3] = (uint8_t)((v >> 24) & 0xff);
}

/* Build a self-consistent table: 21-byte header, Indices[], probed
 * nodes, key/value blob. Node placement mirrors the lookup probe
 * (start = hash % hash_size, linear +1 up to max_tries). Returns the
 * total length, or 0 on placement failure (caller bug). */
static size_t build_tbl(uint8_t *b, size_t cap, const kv *items, size_t n,
                        uint16_t crc, uint8_t version, uint32_t hash_size,
                        uint32_t max_tries) {
    size_t base, cur, i;
    uint32_t slots[MAX_STRINGS];

    if (n > MAX_STRINGS || n > hash_size) return 0;
    base = D2R_TBL_HEADER_SIZE + (size_t)n * 2u +
           (size_t)hash_size * D2R_TBL_NODE_SIZE;
    cur = base;

    for (i = 0; i < n; i++) {
        uint32_t h = d2r_tbl_hash_name(items[i].key);
        uint32_t t, slot = hash_size; /* sentinel: unplaced */
        for (t = 0; t < max_tries; t++) {
            uint32_t cand = (h % hash_size + t) % hash_size;
            size_t j;
            int used = 0;
            for (j = 0; j < i; j++)
                if (slots[j] == cand) used = 1;
            if (!used) {
                slot = cand;
                break;
            }
        }
        if (slot == hash_size) return 0;
        slots[i] = slot;
    }

    /* header */
    memset(b, 0, base);
    tw_u16(b, 0, crc);
    tw_u16(b, 2, (uint16_t)n);
    tw_u32(b, 4, hash_size);
    b[8] = version;
    tw_u32(b, 9, (uint32_t)base); /* DataStartOffset = blob start */
    tw_u32(b, 13, max_tries);
    /* FileSize patched after the blob */

    /* blob first (need absolute offsets), then indices/nodes */
    for (i = 0; i < n; i++) {
        size_t klen = strlen(items[i].key) + 1;
        size_t vlen = strlen(items[i].value) + 1;
        size_t koff = cur, voff = cur + klen;
        if (cur + klen + vlen > cap) return 0;
        memcpy(b + koff, items[i].key, klen);
        memcpy(b + voff, items[i].value, vlen);
        cur += klen + vlen;

        tw_u16(b, D2R_TBL_HEADER_SIZE + i * 2u, (uint16_t)slots[i]);
        {
            uint8_t *node = b + D2R_TBL_HEADER_SIZE + (size_t)n * 2u +
                            (size_t)slots[i] * D2R_TBL_NODE_SIZE;
            node[0] = 1; /* Active */
            tw_u16(node, 1, (uint16_t)i); /* Index = record number */
            tw_u32(node, 3, d2r_tbl_hash_name(items[i].key));
            tw_u32(node, 7, (uint32_t)koff);
            tw_u32(node, 11, (uint32_t)voff);
            tw_u16(node, 15, (uint16_t)vlen); /* includes the NUL */
        }
    }
    tw_u32(b, 17, (uint32_t)cur);
    return cur;
}

static void expect_hit(const d2r_tbl *t, const char *key,
                       const char *want_value, uint32_t want_record) {
    uint32_t rec = 0xFFFFFFFFu, vlen = 0;
    const char *val = NULL;
    int rc = d2r_tbl_lookup(t, key, &rec, &val, &vlen);
    CHECK(rc == D2R_TBL_OK);
    if (rc != D2R_TBL_OK) return;
    CHECK_STR(val, want_value);
    CHECK(vlen == strlen(want_value));
    CHECK(rec == want_record);
    /* NULL out-args are allowed */
    CHECK(d2r_tbl_lookup(t, key, NULL, NULL, NULL) == D2R_TBL_OK);
}

/* ------------------------------------------------------------------ *
 * Cases
 * ------------------------------------------------------------------ */

static void test_args_and_hash(void) {
    d2r_tbl t;
    CHECK(d2r_tbl_open(NULL, (const uint8_t *)"", 0) == D2R_TBL_ERR_ARG);
    CHECK(d2r_tbl_open(&t, NULL, 5) == D2R_TBL_ERR_ARG);
    CHECK(d2r_tbl_open(&t, NULL, 0) == D2R_TBL_ERR_TRUNCATED);
    CHECK(d2r_tbl_open(&t, (const uint8_t *)"x", 0) == D2R_TBL_ERR_TRUNCATED);
    CHECK(d2r_tbl_count(NULL) == 0);
    CHECK(d2r_tbl_lookup(NULL, "a", NULL, NULL, NULL) == D2R_TBL_ERR_ARG);
    {
        static const uint8_t junk[D2R_TBL_HEADER_SIZE] = {0};
        CHECK(d2r_tbl_open(&t, junk, sizeof junk) == D2R_TBL_ERR_BAD_TABLE);
        /* failed open zeroes the handle: a valid but empty table */
        CHECK(d2r_tbl_lookup(&t, "a", NULL, NULL, NULL) ==
              D2R_TBL_ERR_NOT_FOUND);
    }
    CHECK(d2r_tbl_lookup(&t, NULL, NULL, NULL, NULL) == D2R_TBL_ERR_ARG);

    /* ELF-style vectors: empty -> 0, "a" -> 0x61, and the independently pinned
     * collision pair (verified independently in Python). */
    CHECK(d2r_tbl_hash_name("") == 0);
    CHECK(d2r_tbl_hash_name(NULL) == 0);
    CHECK(d2r_tbl_hash_name("a") == 0x61u);
    CHECK(d2r_tbl_hash_name("Alpha") == 4732641u);
    CHECK(d2r_tbl_hash_name("alpha") == 6829793u);
    CHECK(d2r_tbl_hash_name("abcdefghi") == 162245225u);
    CHECK(d2r_tbl_hash_name("\x80") == 268435312u);
    CHECK(d2r_tbl_hash_name("\xff") == 268435215u);
    CHECK(d2r_tbl_hash_name("caf\xe9") == 431945u);
    CHECK(d2r_tbl_hash_name("\x80\x81\xff") == 268396543u);
    CHECK(d2r_tbl_hash_name("A\0tail") == 65u);
    CHECK(d2r_tbl_hash_name("aq") == d2r_tbl_hash_name("ba"));
    CHECK(d2r_tbl_hash_name("aq") == 1665u);
    CHECK(d2r_tbl_hash_name("aq") == d2r_tbl_hash_name("aq"));
}

static void test_empty(void) {
    static uint8_t buf[BLOB_CAP];
    d2r_tbl t;
    size_t len = build_tbl(buf, sizeof buf, NULL, 0, 0xBEEF, 1, 4, 4);
    CHECK(len != 0);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    CHECK(t.crc == 0xBEEF); /* CRC exposed as opaque metadata */
    CHECK(t.version == 1);
    CHECK(t.node_count == 0);
    CHECK(t.hash_size == 4);
    CHECK(t.hash_max_tries == 4);
    CHECK(t.declared_size == len);
    CHECK(t.data_start == D2R_TBL_HEADER_SIZE + 4u * D2R_TBL_NODE_SIZE);
    CHECK(d2r_tbl_count(&t) == 0);
    CHECK(d2r_tbl_lookup(&t, "anything", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    CHECK(d2r_tbl_at(&t, 0, NULL, NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
}

static void test_basic(void) {
    static uint8_t buf[BLOB_CAP];
    static const kv items[] = {
        {"str_gold", "Gold"},
        {"str_exit", "Exit"},
        {"str_hell", "Hell"},
        {"", "empty key value"}, /* robustness: ELF-style("") path */
    };
    d2r_tbl t;
    size_t len, i;
    len = build_tbl(buf, sizeof buf, items, 4, 0x1234, 2, 8, 8);
    CHECK(len != 0);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    CHECK(d2r_tbl_count(&t) == 4);
    CHECK(t.version == 2);
    expect_hit(&t, "str_gold", "Gold", 0);
    expect_hit(&t, "str_exit", "Exit", 1);
    expect_hit(&t, "str_hell", "Hell", 2);
    expect_hit(&t, "", "empty key value", 3);
    CHECK(d2r_tbl_lookup(&t, "str_GOLD", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND); /* case-sensitive */
    CHECK(d2r_tbl_lookup(&t, "str_goldx", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    /* value view excludes the stored NUL */
    {
        const char *val = NULL;
        uint32_t vlen = 0;
        CHECK(d2r_tbl_lookup(&t, "str_gold", NULL, &val, &vlen) == D2R_TBL_OK);
        CHECK(vlen == 4);
        CHECK(val[4] == '\0'); /* NUL still there in the borrowed buffer */
    }
    /* iteration order = node-array order; nodes hold Index = record */
    for (i = 0; i < 4; i++) {
        uint32_t rec = 0xFFFFFFFFu, vlen = 0;
        const char *key = NULL, *val = NULL;
        CHECK(d2r_tbl_at(&t, (uint32_t)i, &rec, &key, &val, &vlen) ==
              D2R_TBL_OK);
        CHECK_STR(key, items[i].key);
        CHECK_STR(val, items[i].value);
        CHECK(rec == i);
        CHECK(vlen == strlen(items[i].value));
    }
    CHECK(d2r_tbl_at(&t, 4, NULL, NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    CHECK(t.data_start == D2R_TBL_HEADER_SIZE + 2u * 4u +
                              8u * D2R_TBL_NODE_SIZE);
}

static void test_collisions_and_dups(void) {
    static uint8_t buf[BLOB_CAP];
    /* Genuine ELF-style collision: distinct keys, identical hash value. */
    static const kv items[] = {
        {"aq", "collision A"},
        {"ba", "collision B"},
        {"other", "other value"},
    };
    d2r_tbl t;
    size_t len = build_tbl(buf, sizeof buf, items, 3, 1, 1, 8, 8);
    CHECK(len != 0);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    expect_hit(&t, "aq", "collision A", 0);
    expect_hit(&t, "ba", "collision B", 1);
    expect_hit(&t, "other", "other value", 2);

    /* Duplicate key: the first node in probe order wins. build_tbl
     * places the second copy in the next free probed slot. */
    {
        static uint8_t buf2[BLOB_CAP];
        static const kv dups[] = {
            {"twin", "first wins"},
            {"twin", "second loses"},
        };
        d2r_tbl t2;
        uint32_t rec = 0;
        size_t len2 = build_tbl(buf2, sizeof buf2, dups, 2, 1, 1, 4, 4);
        CHECK(len2 != 0);
        CHECK(d2r_tbl_open(&t2, buf2, len2) == D2R_TBL_OK);
        expect_hit(&t2, "twin", "first wins", 0);
        CHECK(d2r_tbl_lookup(&t2, "twin", &rec, NULL, NULL) == D2R_TBL_OK);
        CHECK(rec == 0);
        CHECK(d2r_tbl_count(&t2) == 2); /* both nodes active, one masked */
    }

    /* Stored-hash mismatch: an active node whose HashValue does not
     * match the key's computed hash still resolves by key. */
    {
        static uint8_t buf3[BLOB_CAP];
        d2r_tbl t3;
        size_t len3 = build_tbl(buf3, sizeof buf3, items, 3, 1, 1, 8, 8);
        uint32_t h = d2r_tbl_hash_name("other");
        uint32_t slot = h % 8, tries;
        CHECK(len3 != 0);
        /* find the "other" node via its key offset and corrupt its
         * stored hash */
        for (tries = 0; tries < 8; tries++) {
            uint32_t s = (slot + tries) % 8;
            size_t nb = D2R_TBL_HEADER_SIZE + 3u * 2u +
                        (size_t)s * D2R_TBL_NODE_SIZE;
            uint32_t koff;
            if (buf3[nb] != 1) continue;
            koff = (uint32_t)buf3[nb + 7] |
                   ((uint32_t)buf3[nb + 8] << 8) |
                   ((uint32_t)buf3[nb + 9] << 16) |
                   ((uint32_t)buf3[nb + 10] << 24);
            if (memcmp(buf3 + koff, "other", 6) == 0) {
                tw_u32(buf3, nb + 3, h ^ 0xDEADu); /* HashValue */
                CHECK(d2r_tbl_open(&t3, buf3, len3) == D2R_TBL_OK);
                CHECK(d2r_tbl_lookup(&t3, "other", NULL, NULL, NULL) ==
                      D2R_TBL_OK);
                CHECK(d2r_tbl_count(&t3) == 3); /* still reachable */
                break;
            }
        }
        CHECK(tries < 8); /* node was actually found and corrupted */
    }
}

static void test_inactive_and_unnamed(void) {
    static uint8_t buf[BLOB_CAP];
    static const kv items[] = {
        {"x", "unnamed zero"},   /* "x" = unnamed, addressed "#0" */
        {"X", "unnamed one"},    /* "X" = unnamed, addressed "#1" */
        {"str_named", "named"},
    };
    d2r_tbl t;
    size_t len = build_tbl(buf, sizeof buf, items, 3, 1, 1, 8, 8);
    CHECK(len != 0);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    /* "#N" record addressing bypasses the hash path */
    expect_hit(&t, "#0", "unnamed zero", 0);
    expect_hit(&t, "#1", "unnamed one", 1);
    expect_hit(&t, "#2", "named", 2);
    /* the literal keys still resolve through the hash path */
    expect_hit(&t, "x", "unnamed zero", 0);
    expect_hit(&t, "X", "unnamed one", 1);
    /* malformed / out-of-range record addressing */
    CHECK(d2r_tbl_lookup(&t, "#3", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    CHECK(d2r_tbl_lookup(&t, "#", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    CHECK(d2r_tbl_lookup(&t, "#x", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    CHECK(d2r_tbl_lookup(&t, "#1x", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    CHECK(d2r_tbl_lookup(&t, "#4294967296", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND); /* u32 overflow */

    /* deactivate record 1 ("X"): locate its node BY KEY, then clear
     * Active — gone from key lookup, "#N" addressing and iteration */
    {
        uint32_t h = d2r_tbl_hash_name("X");
        uint32_t tries;
        int done = 0;
        for (tries = 0; tries < 8 && !done; tries++) {
            uint32_t s = (h % 8 + tries) % 8;
            size_t nb = D2R_TBL_HEADER_SIZE + 3u * 2u +
                        (size_t)s * D2R_TBL_NODE_SIZE;
            uint32_t koff;
            if (buf[nb] != 1) continue;
            koff = (uint32_t)buf[nb + 7] | ((uint32_t)buf[nb + 8] << 8) |
                   ((uint32_t)buf[nb + 9] << 16) |
                   ((uint32_t)buf[nb + 10] << 24);
            if (memcmp(buf + koff, "X", 2) == 0) {
                buf[nb] = 0; /* Active = 0 */
                done = 1;
            }
        }
        CHECK(done);
    }
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    CHECK(d2r_tbl_count(&t) == 3); /* declared records unchanged */
    CHECK(t.active_count == 2);    /* one node now unusable */
    CHECK(d2r_tbl_lookup(&t, "X", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    CHECK(d2r_tbl_lookup(&t, "#1", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND); /* Indices[1] -> inactive node */
    CHECK(d2r_tbl_at(&t, 1, NULL, NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND); /* iteration skips it too */
    expect_hit(&t, "#0", "unnamed zero", 0);
    expect_hit(&t, "#2", "named", 2);
}

/* Raw hand-built table for probe geometry the writer cannot express:
 * nodes at slots their hash does not point at. Residues verified in
 * Python: ELF-style("icg") % 4 == 3, ELF-style("oai") % 4 == 1. */
static void test_probe_geometry(void) {
    static uint8_t buf[BLOB_CAP];
    d2r_tbl t;
    size_t cur, base, nb0, nb1;
    /* hash_size 4, max_tries 2; indices (2 records) + 4 nodes, then
     * the key/value blob — the layout d2r_tbl_open expects. */
    const uint32_t hs = 4, tries_max = 2;
    const char *k0 = "icg"; /* h % 4 == 3, stored at slot 0: probe start
                               3 (inactive) -> wrap to 0 on try 1 */
    const char *k1 = "oai"; /* h % 4 == 1, stored at slot 1: first try */
    const char *v0 = "I3";
    const char *v1 = "O1";

    CHECK(d2r_tbl_hash_name("icg") % 4 == 3);
    CHECK(d2r_tbl_hash_name("oai") % 4 == 1);

    base = D2R_TBL_HEADER_SIZE + 2u * 2u + (size_t)hs * D2R_TBL_NODE_SIZE;
    nb0 = D2R_TBL_HEADER_SIZE + 2u * 2u;
    nb1 = nb0 + D2R_TBL_NODE_SIZE;
    memset(buf, 0, base + 64);
    tw_u16(buf, 0, 0x0001);           /* CRC */
    tw_u16(buf, 2, 2);                /* NodesNumber */
    tw_u32(buf, 4, hs);
    buf[8] = 1;                       /* Version */
    tw_u32(buf, 9, (uint32_t)base);   /* DataStartOffset */
    tw_u32(buf, 13, tries_max);
    tw_u16(buf, D2R_TBL_HEADER_SIZE + 0, 0); /* Indices[0] -> slot 0 */
    tw_u16(buf, D2R_TBL_HEADER_SIZE + 2, 1); /* Indices[1] -> slot 1 */

    cur = base;
    {
        size_t k0o = cur, v0o, k1o, v1o;
        memcpy(buf + k0o, k0, strlen(k0) + 1);
        cur += strlen(k0) + 1;
        v0o = cur;
        memcpy(buf + v0o, v0, strlen(v0) + 1);
        cur += strlen(v0) + 1;
        k1o = cur;
        memcpy(buf + k1o, k1, strlen(k1) + 1);
        cur += strlen(k1) + 1;
        v1o = cur;
        memcpy(buf + v1o, v1, strlen(v1) + 1);
        cur += strlen(v1) + 1;

        /* node @ slot 0: icg's hash, record 0 */
        buf[nb0 + 0] = 1; /* Active */
        tw_u16(buf, nb0 + 1, 0); /* Index */
        tw_u32(buf, nb0 + 3, d2r_tbl_hash_name(k0));
        tw_u32(buf, nb0 + 7, (uint32_t)k0o);
        tw_u32(buf, nb0 + 11, (uint32_t)v0o);
        tw_u16(buf, nb0 + 15, (uint16_t)(strlen(v0) + 1));
        /* node @ slot 1: oai's hash, record 1 */
        buf[nb1 + 0] = 1;
        tw_u16(buf, nb1 + 1, 1);
        tw_u32(buf, nb1 + 3, d2r_tbl_hash_name(k1));
        tw_u32(buf, nb1 + 7, (uint32_t)k1o);
        tw_u32(buf, nb1 + 11, (uint32_t)v1o);
        tw_u16(buf, nb1 + 15, (uint16_t)(strlen(v1) + 1));
        tw_u32(buf, 17, (uint32_t)cur);
    }

    CHECK(d2r_tbl_open(&t, buf, cur) == D2R_TBL_OK);
    /* "icg" probes slot 3 (inactive, try 0) then slot 0 (hit, try 1):
     * wraps past the end within the 2-try budget. */
    expect_hit(&t, "icg", "I3", 0);
    expect_hit(&t, "oai", "O1", 1);
    expect_hit(&t, "#0", "I3", 0); /* record addressing agrees */
    expect_hit(&t, "#1", "O1", 1);

    /* Probe-budget exhaustion: "icg" needs 2 tries; with max_tries 1
     * the node at slot 0 is unreachable. */
    tw_u32(buf, 13, 1);
    CHECK(d2r_tbl_open(&t, buf, cur) == D2R_TBL_OK);
    CHECK(d2r_tbl_lookup(&t, "icg", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    expect_hit(&t, "oai", "O1", 1); /* still reachable in one try */

    /* Zero budget: nothing reachable by key; records still resolve. */
    tw_u32(buf, 13, 0);
    CHECK(d2r_tbl_open(&t, buf, cur) == D2R_TBL_OK);
    CHECK(d2r_tbl_lookup(&t, "oai", NULL, NULL, NULL) ==
          D2R_TBL_ERR_NOT_FOUND);
    expect_hit(&t, "#1", "O1", 1);
}

static void test_header_fields(void) {
    static uint8_t buf[BLOB_CAP];
    static const kv items[] = {{"str_a", "A"}};
    d2r_tbl t;
    size_t len = build_tbl(buf, sizeof buf, items, 1, 0xCAFE, 7, 4, 4);
    CHECK(len != 0);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    CHECK(t.version == 7);
    CHECK(t.crc == 0xCAFE);
    /* Declared FileSize mismatch is tolerated (buffer length wins). */
    tw_u32(buf, 17, 0xFFFFFFFFu);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    CHECK(t.declared_size == 0xFFFFFFFFu);
    expect_hit(&t, "str_a", "A", 0);
    /* Hostile geometry: HashTableSize far beyond the buffer. */
    tw_u32(buf, 4, 0x01000000u);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_ERR_TRUNCATED);
    /* absurd-but-fitting geometry still bounded by buffer length */
    tw_u32(buf, 4, (uint32_t)((len - D2R_TBL_HEADER_SIZE) /
                              D2R_TBL_NODE_SIZE));
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
}

static void test_truncation_sweep(void) {
    static uint8_t buf[BLOB_CAP];
    static const kv items[] = {
        {"str_gold", "Gold"},
        {"str_exit", "Exit"},
        {"str_hell", "Hell"},
    };
    d2r_tbl t;
    size_t len = build_tbl(buf, sizeof buf, items, 3, 1, 1, 8, 8), n;
    CHECK(len != 0);
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK);
    for (n = 0; n < len; n++) {
        /* Every prefix must fail: below the node region it is geometry,
         * above it the buffer ends inside some declared string. */
        CHECK(d2r_tbl_open(&t, buf, n) == D2R_TBL_ERR_TRUNCATED);
    }
    CHECK(d2r_tbl_open(&t, buf, len) == D2R_TBL_OK); /* full length only */
}

static void test_garble_sweep(void) {
    static uint8_t buf[BLOB_CAP], mut[BLOB_CAP];
    static const kv items[] = {
        {"str_gold", "Gold"},
        {"str_exit", "Exit"},
    };
    d2r_tbl t;
    size_t len = build_tbl(buf, sizeof buf, items, 2, 1, 1, 8, 8), i;
    CHECK(len != 0);
    for (i = 0; i < len; i++) {
        int rc;
        memcpy(mut, buf, len);
        mut[i] = (uint8_t)(mut[i] ^ 0xFF);
        rc = d2r_tbl_open(&t, mut, len);
        /* any outcome is fine as long as it is a defined code and
         * follow-up calls stay safe (ASan/UBSan run these) */
        CHECK(rc == D2R_TBL_OK || rc == D2R_TBL_ERR_TRUNCATED ||
              rc == D2R_TBL_ERR_BAD_TABLE || rc == D2R_TBL_ERR_ARG);
        (void)d2r_tbl_lookup(&t, "str_gold", NULL, NULL, NULL);
        (void)d2r_tbl_at(&t, 0, NULL, NULL, NULL, NULL);
        (void)d2r_tbl_count(&t);
    }
    /* garbage buffer with plausible header size */
    for (i = 0; i < len; i++) buf[i] = (uint8_t)(i * 7u + 3u);
    rc_no_crash(buf, len);
}

static void rc_no_crash(const uint8_t *b, size_t len) {
    d2r_tbl t;
    uint32_t i;
    int rc = d2r_tbl_open(&t, b, len);
    (void)d2r_tbl_lookup(&t, "zzz", NULL, NULL, NULL);
    for (i = 0; i < 4; i++) (void)d2r_tbl_at(&t, i, NULL, NULL, NULL, NULL);
    CHECK(rc == D2R_TBL_OK || rc == D2R_TBL_ERR_TRUNCATED ||
          rc == D2R_TBL_ERR_BAD_TABLE || rc == D2R_TBL_ERR_ARG);
}

/* ------------------------------------------------------------------ *
 * LNG evidence (read-only; facts only, no game bytes printed)
 * ------------------------------------------------------------------ */

static void test_lng_evidence(void) {
    const char *cands[3] = {"priv/game/1.14d/D2.LNG",
                            "../../priv/game/1.14d/D2.LNG",
                            "/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/priv/game/1.14d/D2.LNG"};
    FILE *f = NULL;
    const char *path = NULL;
    uint8_t head[1024];
    size_t got, ci;
    long size;

    for (ci = 0; ci < 3 && f == NULL; ci++) {
        f = fopen(cands[ci], "rb");
        if (f != NULL) path = cands[ci];
    }
    if (f == NULL) {
        puts("tbl lng-evidence: SKIP (priv/game/1.14d/D2.LNG absent)");
        return;
    }
    got = fread(head, 1, sizeof head, f);
    (void)fseek(f, 0, SEEK_END);
    size = ftell(f);
    fclose(f);
    printf("tbl lng-evidence: %s size=%ld read=%zu magic=%02x%02x\n",
           path, size, got, head[0], head[1]);
    checks++;
    if (got >= 0x40 && head[0] == 'M' && head[1] == 'Z') {
        uint32_t e_lfanew = (uint32_t)head[0x3c] |
                            ((uint32_t)head[0x3d] << 8) |
                            ((uint32_t)head[0x3e] << 16) |
                            ((uint32_t)head[0x3f] << 24);
        printf("tbl lng-evidence: MZ header, e_lfanew=%u", e_lfanew);
        checks++;
        if (e_lfanew + 4 <= got && memcmp(head + e_lfanew, "PE\0\0", 4) == 0) {
            uint16_t machine =
                (uint16_t)(head[e_lfanew + 4] |
                           ((uint16_t)head[e_lfanew + 5] << 8));
            uint16_t nsec =
                (uint16_t)(head[e_lfanew + 6] |
                           ((uint16_t)head[e_lfanew + 7] << 8));
            uint16_t opt = 0;
            if (e_lfanew + 24 <= got)
                opt = (uint16_t)(head[e_lfanew + 20] |
                                 ((uint16_t)head[e_lfanew + 21] << 8));
            printf(", PE machine=0x%04x sections=%u opt_hdr=%u\n",
                   machine, nsec, opt);
            checks++;
            if (e_lfanew + 24u + opt + (uint32_t)nsec * 40u <= got) {
                uint16_t s;
                size_t so = e_lfanew + 24u + opt;
                for (s = 0; s < nsec; s++, so += 40) {
                    char name[9];
                    uint16_t c;
                    for (c = 0; c < 8; c++) {
                        char ch = (char)head[so + c];
                        name[c] = isprint((unsigned char)ch) ? ch : '?';
                    }
                    name[8] = '\0';
                    printf("tbl lng-evidence: section[%u] name=%s\n",
                           s, name);
                }
                checks++;
            }
        } else {
            printf("\n");
        }
    }
    puts("tbl lng-evidence: recorded (facts only; no game bytes emitted)");
}

int main(void) {
    test_args_and_hash();
    test_empty();
    test_basic();
    test_collisions_and_dups();
    test_inactive_and_unnamed();
    test_probe_geometry();
    test_header_fields();
    test_truncation_sweep();
    test_garble_sweep();
    test_lng_evidence();
    if (failed != 0) {
        printf("runtime tbl: FAIL (%u of %u checks failed)\n", failed,
               failed + checks);
        return 1;
    }
    printf("runtime tbl: PASS (%u checks)\n", checks);
    return 0;
}
