/* d2r/lng_rtstring_test.c — authored-fixture tests for the RT_STRING
 * (STRINGTABLE) decode path of the PE32 resource (language DLL) reader.
 *
 * RT_STRING is the payload class the other language packs' LNG files
 * actually use (the real 1.14d D2.LNG carries none — it is accelerator +
 * messagetable, see docs/fleet/LNG_READER.md). Win32 format as
 * implemented by d2r_lng_string(): each STRINGTABLE leaf holds exactly
 * 16 slots; every slot is a u16 code-unit count (CHARACTERS, not bytes)
 * followed by that many UTF-16LE code units; an empty slot is a single
 * 0x0000 count. String ID -> leaf mapping is the caller's job, the
 * LoadString shape: leaf NAME = (id >> 4) + 1, slot = id & 15.
 *
 * Every fixture is BUILT here by an in-test writer following the
 * tools/recomp/test_pe.py builder conventions (same style as
 * runtime/src/lng_test.c): synthesized DOS/COFF/PE32 headers + one raw
 * ".rsrc" section, payloads placed by RVA — no Blizzard bytes. Three
 * RT_STRING leaves (names 1, 2, 257):
 *   name 1   ids 0..15   full block, all 16 slots non-empty
 *   name 2   ids 16..31  partially filled (slots 0..5, then empties)
 *   name 257 ids 4096..4111  slot 1 = id 4097 = a 4097-char string
 * Consecutive ids 15 -> 16 cross the block boundary; id 4097 lands in
 * block 257 slot 1 — strings never span leaves, ids do.
 *
 * Coverage: open/find round-trips, byte-exact slot extraction (UTF-16
 * memcmp against authored expectations, empty slots -> NOT_FOUND, cch
 * counted in code units incl. surrogates), the id -> (block, slot)
 * map across the boundary, the 4097-char string end to end (incl. the
 * d2r_lng_utf8 truncation boundary at 4*cch + 1), hostile leaf sizes
 * and inflated length prefixes (BAD_OFFSET), an all-empty block, raw
 * view semantics (patched bytes surface), provenance/NULL args,
 * determinism, and a read-only real-evidence smoke (facts only, SKIP
 * when priv/ is absent).
 */
#include "d2r/lng.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
static unsigned failed;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            failed++;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

#define CHECK_STR(got, want)                                               \
    do {                                                                   \
        const char *g_ = (got);                                            \
        CHECK(g_ != NULL && strcmp(g_, (want)) == 0);                      \
    } while (0)

/* ------------------------------------------------------------------ *
 * Fixture writer (test_pe.py conventions, in C)
 * ------------------------------------------------------------------ */

#define FIX_HDRS    0x400u /* SizeOfHeaders: DOS + PE + one section     */
#define FIX_RSRC_VA 0x1000u /* the .rsrc section's RVA                  */
#define FIX_SPAN    0x2280u /* .rsrc VirtualSize == SizeOfRawData       */
#define FIX_LEN     (FIX_HDRS + FIX_SPAN)

static void wr16(uint8_t *b, size_t off, uint16_t v) {
    b[off]     = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)(v >> 8);
}

static void wr32(uint8_t *b, size_t off, uint32_t v) {
    b[off]     = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)((v >> 8) & 0xff);
    b[off + 2] = (uint8_t)((v >> 16) & 0xff);
    b[off + 3] = (uint8_t)((v >> 24) & 0xff);
}

/* Write a blob at an RVA inside the .rsrc section (file layout). */
static void put(uint8_t *b, uint32_t rva, const void *blob, size_t n) {
    memcpy(b + (size_t)(rva - FIX_RSRC_VA) + FIX_HDRS, blob, n);
}

/* IMAGE_RESOURCE_DIRECTORY header + n entries (id/high-bit pairs). */
static void put_dir(uint8_t *b, uint32_t rva, const uint32_t *names,
                    const uint32_t *offs, uint32_t n, uint16_t nname) {
    uint8_t hdr[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    wr16(hdr, 12, nname);
    wr16(hdr, 14, (uint16_t)(n - nname));
    put(b, rva, hdr, sizeof hdr);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t e[8];
        wr32(e, 0, names[i]);
        wr32(e, 4, offs[i]);
        put(b, rva + 16 + 8 * i, e, sizeof e);
    }
}

static void put_data_entry(uint8_t *b, uint32_t rva, uint32_t data_rva,
                           uint32_t size, uint32_t codepage) {
    uint8_t e[16];
    wr32(e, 0, data_rva);
    wr32(e, 4, size);
    wr32(e, 8, codepage);
    wr32(e, 12, 0);
    put(b, rva, e, sizeof e);
}

/* Tree + payload RVA map. */
#define RVA_ROOT     0x1000u
#define RVA_NAME_DIR 0x1018u /* type 6's name dir: entries 1, 2, 257     */
#define RVA_LANG_1   0x1040u
#define RVA_LANG_2   0x1058u
#define RVA_LANG_257 0x1070u
#define RVA_DE_1     0x1088u /* data entries                             */
#define RVA_DE_2     0x1098u
#define RVA_DE_257   0x10A8u
#define RVA_BLOB_1   0x10C0u /* block name 1: full 16-slot block         */
#define RVA_BLOB_2   0x11F0u /* block name 2: partially filled           */
#define RVA_BLOB_257 0x123Au /* block name 257: the 4097-char string     */

#define BLOB1_LEN   304u  /* 16 slots, cch 1..16                        */
#define BLOB2_LEN   74u   /* 6 filled slots + 10 empty (2 B each)       */
#define BLOB3_LEN   8226u /* 2 + (2 + 2*4097) + 14*2                    */
#define LONG_CCH    4097u
#define DIR_EXTENT  0xC8u /* data-dir extent: the tree only, no payloads */

#define OFF_DE_1  ((size_t)(RVA_DE_1 - FIX_RSRC_VA) + FIX_HDRS)
#define OFF_DE_2  ((size_t)(RVA_DE_2 - FIX_RSRC_VA) + FIX_HDRS)
#define OFF_DE_257 ((size_t)(RVA_DE_257 - FIX_RSRC_VA) + FIX_HDRS)
#define OFF_BLOB_1 ((size_t)(RVA_BLOB_1 - FIX_RSRC_VA) + FIX_HDRS)
#define OFF_BLOB_2 ((size_t)(RVA_BLOB_2 - FIX_RSRC_VA) + FIX_HDRS)
#define OFF_BLOB_257 ((size_t)(RVA_BLOB_257 - FIX_RSRC_VA) + FIX_HDRS)

/* Authored expectations: per-slot borrowed-view mirrors. */
struct slotref {
    const uint8_t *p; /* expected UTF-16LE bytes                    */
    uint16_t       cch; /* expected code-unit count                  */
};

static uint8_t  exp1[BLOB1_LEN];
static uint8_t  exp2[BLOB2_LEN];
static uint8_t  exp3[BLOB3_LEN];
static struct slotref ref1[16], ref2[6], longref;

/* Block name 1, ids 0..15: slot i has cch = i+1; default fill char
 * 'A'+i; slot 13 is 14 x U+00E9; slot 15 is a surrogate pair (U+1F638)
 * + 14 'z' — cch counts code units, bytes differ. */
static void fill_block1(void) {
    size_t p = 0;
    for (uint32_t i = 0; i < 16; i++) {
        uint16_t n = (uint16_t)(i + 1);
        wr16(exp1, p, n);
        p += 2;
        ref1[i].p   = exp1 + p;
        ref1[i].cch = n;
        for (uint16_t k = 0; k < n; k++) {
            uint16_t u = (uint16_t)('A' + i);
            if (i == 13) {
                u = 0x00E9;
            } else if (i == 15) {
                u = k == 0 ? 0xD83D : k == 1 ? 0xDE38 : (uint16_t)'z';
            }
            wr16(exp1, p, u);
            p += 2;
        }
    }
}

/* Block name 2, ids 16..31: slots 0..5 filled ('a'+j x j+1), slots
 * 6..15 empty (single 0x0000 each) — the empty-slot skip path. */
static void fill_block2(void) {
    size_t p = 0;
    for (uint32_t j = 0; j < 16; j++) {
        if (j < 6) {
            uint16_t n = (uint16_t)(j + 1);
            wr16(exp2, p, n);
            p += 2;
            ref2[j].p   = exp2 + p;
            ref2[j].cch = n;
            for (uint16_t k = 0; k < n; k++) {
                wr16(exp2, p, (uint16_t)('a' + j));
                p += 2;
            }
        } else {
            wr16(exp2, p, 0);
            p += 2;
        }
    }
}

/* Block name 257, ids 4096..4111: slot 1 (id 4097) is the 4097-char
 * string ('a' + k%26), every other slot empty. */
static void fill_block257(void) {
    size_t p = 0;
    wr16(exp3, p, 0); /* slot 0 empty */
    p += 2;
    wr16(exp3, p, LONG_CCH);
    p += 2;
    longref.p   = exp3 + p;
    longref.cch = LONG_CCH;
    for (uint32_t k = 0; k < LONG_CCH; k++) {
        wr16(exp3, p, (uint16_t)('a' + k % 26));
        p += 2;
    }
    for (uint32_t s = 2; s < 16; s++) { /* slots 2..15 empty */
        wr16(exp3, p, 0);
        p += 2;
    }
}

static size_t build_resource_pe(uint8_t *b, size_t cap) {
    if (cap < FIX_LEN) return 0;
    memset(b, 0, FIX_LEN);

    /* ---- DOS header ---- */
    b[0] = 'M';
    b[1] = 'Z';
    wr32(b, 0x3C, 0x40);

    /* ---- COFF header ---- */
    b[0x40] = 'P';
    b[0x41] = 'E';
    wr16(b, 0x44, 0x014C);      /* machine i386       */
    wr16(b, 0x46, 1);           /* one section        */
    wr32(b, 0x48, 0);           /* timestamp          */
    wr16(b, 0x54, 224);         /* size of optional   */
    wr16(b, 0x56, 0x2102);      /* characteristics    */

    /* ---- optional header, PE32 (96 bytes + 16 data dirs) ---- */
    {
        size_t o = 0x58;
        wr16(b, o + 0, 0x010B);      /* PE32 magic                   */
        wr32(b, o + 16, 0);          /* AddressOfEntryPoint: none    */
        wr32(b, o + 20, 0x1000);     /* BaseOfCode                   */
        wr32(b, o + 28, 0x00400000); /* ImageBase                    */
        wr32(b, o + 32, 0x1000);     /* SectionAlignment             */
        wr32(b, o + 36, 0x200);      /* FileAlignment                */
        wr32(b, o + 56, 0x4000);     /* SizeOfImage                  */
        wr32(b, o + 60, FIX_HDRS);   /* SizeOfHeaders                */
        wr16(b, o + 68, 2);          /* Subsystem GUI                */
        wr16(b, o + 70, 0);          /* DllCharacteristics           */
        wr32(b, o + 92, 16);         /* NumberOfRvaAndSizes          */
        /* data directory [2] = resource directory (tree extent only) */
        wr32(b, o + 96 + 8 * 2 + 0, FIX_RSRC_VA);
        wr32(b, o + 96 + 8 * 2 + 4, DIR_EXTENT);
    }

    /* ---- section table: one ".rsrc", raw at FIX_HDRS ---- */
    {
        size_t s = 0x58 + 224;
        memcpy(b + s, ".rsrc", 6);
        wr32(b, s + 8, FIX_SPAN);        /* VirtualSize           */
        wr32(b, s + 12, FIX_RSRC_VA);    /* VirtualAddress        */
        wr32(b, s + 16, FIX_SPAN);       /* SizeOfRawData         */
        wr32(b, s + 20, FIX_HDRS);       /* PointerToRawData      */
        wr32(b, s + 36, 0x40000040);     /* initialized, read     */
    }

    /* ---- resource tree: one type (6 RT_STRING), 3 names ---- */
    {
        const uint32_t rnames[1] = {6};
        const uint32_t roffs[1]  = {0x80000000u | (RVA_NAME_DIR - FIX_RSRC_VA)};
        put_dir(b, RVA_ROOT, rnames, roffs, 1, 0);

        const uint32_t nnames[3] = {1, 2, 257};
        const uint32_t noffs[3]  = {0x80000000u | (RVA_LANG_1 - FIX_RSRC_VA),
                                    0x80000000u | (RVA_LANG_2 - FIX_RSRC_VA),
                                    0x80000000u | (RVA_LANG_257 - FIX_RSRC_VA)};
        put_dir(b, RVA_NAME_DIR, nnames, noffs, 3, 0);

        const uint32_t ln[1] = {0x409};
        const uint32_t lo1[1] = {RVA_DE_1 - FIX_RSRC_VA};
        const uint32_t lo2[1] = {RVA_DE_2 - FIX_RSRC_VA};
        const uint32_t lo3[1] = {RVA_DE_257 - FIX_RSRC_VA};
        put_dir(b, RVA_LANG_1, ln, lo1, 1, 0);
        put_dir(b, RVA_LANG_2, ln, lo2, 1, 0);
        put_dir(b, RVA_LANG_257, ln, lo3, 1, 0);

        put_data_entry(b, RVA_DE_1, RVA_BLOB_1, BLOB1_LEN, 0);
        put_data_entry(b, RVA_DE_2, RVA_BLOB_2, BLOB2_LEN, 0);
        put_data_entry(b, RVA_DE_257, RVA_BLOB_257, BLOB3_LEN, 0);
    }

    /* ---- payloads (the authored expectation blobs themselves) ---- */
    put(b, RVA_BLOB_1, exp1, BLOB1_LEN);
    put(b, RVA_BLOB_2, exp2, BLOB2_LEN);
    put(b, RVA_BLOB_257, exp3, BLOB3_LEN);
    return FIX_LEN;
}

/* ------------------------------------------------------------------ *
 * Cases
 * ------------------------------------------------------------------ */

static uint8_t  fix[FIX_LEN];
static size_t   fix_len;

/* Fetch helper: find the leaf by STRING name, decode one slot. */
static int get_slot(const d2r_lng *t, uint32_t name, uint32_t slot,
                    const void **u16, uint16_t *cch) {
    d2r_lng_entry e;
    int           rc = d2r_lng_find(t, D2R_LNG_RT_STRING, name, 0x409, &e);
    if (rc != D2R_LNG_OK) return rc;
    return d2r_lng_string(t, &e, slot, u16, cch);
}

static void test_open_and_find(void) {
    d2r_lng t;
    CHECK(d2r_lng_open(&t, fix, fix_len) == D2R_LNG_OK);
    CHECK(d2r_lng_count(&t) == 3);
    CHECK(t.rsrc_rva == FIX_RSRC_VA);
    CHECK(t.rsrc_size == DIR_EXTENT);
    CHECK(t.nsections == 1);

    d2r_lng_entry e;
    CHECK(d2r_lng_at(&t, 0, &e) == D2R_LNG_OK);
    CHECK(e.type == D2R_LNG_RT_STRING);
    CHECK(e.name == 1 && e.lang == 0x409);
    CHECK(e.data_len == BLOB1_LEN && e.codepage == 0);
    CHECK(d2r_lng_at(&t, 1, &e) == D2R_LNG_OK);
    CHECK(e.name == 2 && e.data_len == BLOB2_LEN);
    CHECK(d2r_lng_at(&t, 2, &e) == D2R_LNG_OK);
    CHECK(e.name == 257 && e.data_len == BLOB3_LEN);
    CHECK(d2r_lng_at(&t, 3, &e) == D2R_LNG_ERR_NOT_FOUND);

    CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 257, 0x409, &e) == D2R_LNG_OK);
    CHECK(e.data_len == BLOB3_LEN);
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 3, 0x409, &e) ==
          D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 1, 0x407, &e) ==
          D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_MESSAGETABLE, 1, 0x409, &e) ==
          D2R_LNG_ERR_NOT_FOUND);
}

static void check_ref(const d2r_lng *t, uint32_t name, uint32_t slot,
                      const struct slotref *ref) {
    const void *u16 = NULL;
    uint16_t    cch = 0;
    CHECK(get_slot(t, name, slot, &u16, &cch) == D2R_LNG_OK);
    CHECK(cch == ref->cch);
    CHECK(u16 != NULL);
    CHECK(memcmp(u16, ref->p, (size_t)2 * ref->cch) == 0);
}

static void test_full_block(void) {
    d2r_lng t;
    CHECK(d2r_lng_open(&t, fix, fix_len) == D2R_LNG_OK);
    for (uint32_t i = 0; i < 16; i++) check_ref(&t, 1, i, &ref1[i]);

    /* utf8 round-trips: ASCII, the U+00E9 row, the surrogate pair */
    {
        const void *u16 = NULL;
        uint16_t    cch = 0;
        char        utf8[64];
        CHECK(get_slot(&t, 1, 0, &u16, &cch) == D2R_LNG_OK);
        CHECK(d2r_lng_utf8(u16, cch, utf8, sizeof utf8) == D2R_LNG_OK);
        CHECK_STR(utf8, "A");
        CHECK(get_slot(&t, 1, 2, &u16, &cch) == D2R_LNG_OK);
        CHECK(d2r_lng_utf8(u16, cch, utf8, sizeof utf8) == D2R_LNG_OK);
        CHECK_STR(utf8, "CCC");
        CHECK(get_slot(&t, 1, 13, &u16, &cch) == D2R_LNG_OK);
        CHECK(cch == 14); /* 14 code units, 28 UTF-8 bytes */
        CHECK(d2r_lng_utf8(u16, cch, utf8, sizeof utf8) == D2R_LNG_OK);
        CHECK(strlen(utf8) == 28);
        for (size_t k = 0; k < 28; k += 2)
            CHECK(memcmp(utf8 + k, "\xC3\xA9", 2) == 0);
        CHECK(get_slot(&t, 1, 15, &u16, &cch) == D2R_LNG_OK);
        CHECK(cch == 16); /* pair + 14 'z': 18 UTF-8 bytes */
        CHECK(d2r_lng_utf8(u16, cch, utf8, sizeof utf8) == D2R_LNG_OK);
        CHECK_STR(utf8, "\xF0\x9F\x98\xB8zzzzzzzzzzzzzz");
    }

    /* NULL out pointers allowed; bad index / handle rejected */
    {
        const void *u16 = NULL;
        uint16_t    cch = 0;
        d2r_lng_entry e;
        CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 1, 0x409, &e) ==
              D2R_LNG_OK);
        CHECK(d2r_lng_string(&t, &e, 0, NULL, NULL) == D2R_LNG_OK);
        CHECK(d2r_lng_string(&t, &e, 16, &u16, &cch) == D2R_LNG_ERR_ARG);
        CHECK(d2r_lng_string(&t, &e, 0xFFFFFFFFu, &u16, &cch) ==
              D2R_LNG_ERR_ARG);
        CHECK(d2r_lng_string(NULL, &e, 0, &u16, &cch) == D2R_LNG_ERR_ARG);
        {
            d2r_lng_entry foreign;
            memset(&foreign, 0, sizeof foreign);
            CHECK(d2r_lng_string(&t, &foreign, 0, &u16, &cch) ==
                  D2R_LNG_ERR_ARG); /* provenance: not from this handle */
        }
    }
}

static void test_partial_block(void) {
    d2r_lng t;
    const void *u16 = NULL;
    uint16_t    cch = 0;
    CHECK(d2r_lng_open(&t, fix, fix_len) == D2R_LNG_OK);
    for (uint32_t j = 0; j < 6; j++) check_ref(&t, 2, j, &ref2[j]);
    /* slots 6..15 are empty: NOT_FOUND, and the walker skipped their
     * single 0x0000 counts byte-exactly (or the fills above would not
     * have decoded) */
    for (uint32_t j = 6; j < 16; j++)
        CHECK(get_slot(&t, 2, j, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
}

static void test_id_mapping(void) {
    d2r_lng t;
    CHECK(d2r_lng_open(&t, fix, fix_len) == D2R_LNG_OK);
    /* the LoadString shape: leaf NAME = (id >> 4) + 1, slot = id & 15.
     * ids 22..31 hit block 2's empty slots 6..15 -> NOT_FOUND */
    for (uint32_t id = 0; id < 32; id++) {
        const void  *u16 = NULL;
        uint16_t     cch = 0;
        uint32_t     name = (id >> 4) + 1, slot = id & 15;
        int          rc = get_slot(&t, name, slot, &u16, &cch);
        if (id >= 22) {
            CHECK(rc == D2R_LNG_ERR_NOT_FOUND);
            continue;
        }
        CHECK(rc == D2R_LNG_OK);
        if (id < 16) {
            CHECK(cch == ref1[slot].cch);
            CHECK(memcmp(u16, ref1[slot].p, (size_t)2 * cch) == 0);
        } else {
            CHECK(cch == ref2[slot].cch);
            CHECK(memcmp(u16, ref2[slot].p, (size_t)2 * cch) == 0);
        }
    }
    /* the boundary: id 15 is block 1 slot 15, id 16 is block 2 slot 0 */
    {
        const void *u16 = NULL;
        uint16_t    cch = 0;
        CHECK(get_slot(&t, 1, 15, &u16, &cch) == D2R_LNG_OK && cch == 16);
        CHECK(get_slot(&t, 2, 0, &u16, &cch) == D2R_LNG_OK && cch == 1);
        CHECK(memcmp(u16, "a", 2) == 0); /* L"a" */
    }
    /* id 4097 -> block (4097 >> 4) + 1 = 257, slot 1 */
    {
        const void *u16 = NULL;
        uint16_t    cch = 0;
        CHECK(get_slot(&t, (4097u >> 4) + 1, 4097u & 15, &u16, &cch) ==
              D2R_LNG_OK);
        CHECK(cch == LONG_CCH);
        CHECK(memcmp(u16, longref.p, (size_t)2 * LONG_CCH) == 0);
        /* neighbours of 4097 in block 257 are empty */
        CHECK(get_slot(&t, 257, 0, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
        CHECK(get_slot(&t, 257, 2, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
        CHECK(get_slot(&t, 257, 15, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
    }
}

static void test_long_string(void) {
    d2r_lng t;
    static char     utf8[4 * LONG_CCH + 1];
    static uint8_t  want_utf8[LONG_CCH + 1];
    for (uint32_t k = 0; k < LONG_CCH; k++)
        want_utf8[k] = (uint8_t)('a' + k % 26);
    want_utf8[LONG_CCH] = 0;

    CHECK(d2r_lng_open(&t, fix, fix_len) == D2R_LNG_OK);
    const void *u16 = NULL;
    uint16_t    cch = 0;
    CHECK(get_slot(&t, 257, 1, &u16, &cch) == D2R_LNG_OK);
    CHECK(cch == LONG_CCH); /* u16 count fits: 4097 < 65536 */
    CHECK(memcmp(u16, longref.p, (size_t)2 * LONG_CCH) == 0);

    /* end-to-end utf8: cap 4*cch + 1 always suffices */
    CHECK(d2r_lng_utf8(u16, cch, utf8, sizeof utf8) == D2R_LNG_OK);
    CHECK(memcmp(utf8, want_utf8, LONG_CCH + 1) == 0);

    /* the truncation boundary: 4097 ASCII chars need cap 4098 */
    CHECK(d2r_lng_utf8(u16, cch, utf8, LONG_CCH + 1) == D2R_LNG_OK);
    CHECK(d2r_lng_utf8(u16, cch, utf8, LONG_CCH) == D2R_LNG_ERR_TRUNCATED);
    CHECK(strlen(utf8) == LONG_CCH - 1); /* maximal prefix + NUL */
    CHECK(memcmp(utf8, want_utf8, LONG_CCH - 1) == 0);

    /* empty slots on BOTH sides of the 8194-byte body: the decoder's
     * skip across the long string is byte-exact */
    CHECK(get_slot(&t, 257, 0, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
    CHECK(get_slot(&t, 257, 2, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
    CHECK(get_slot(&t, 257, 15, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
}

/* Patch the fixture and observe decoder behavior on damaged leaves. */
static void test_variants(void) {
    d2r_lng t;
    uint8_t v[FIX_LEN];
    const void *u16 = NULL;
    uint16_t    cch = 0;

    /* data entry size cut inside the long string's body */
    memcpy(v, fix, FIX_LEN);
    wr32(v, OFF_DE_257 + 4, 8197); /* 2 (slot0) + 2 (cch) + 8193 */
    CHECK(d2r_lng_open(&t, v, FIX_LEN) == D2R_LNG_OK);
    CHECK(get_slot(&t, 257, 0, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
    CHECK(get_slot(&t, 257, 1, &u16, &cch) == D2R_LNG_ERR_BAD_OFFSET);

    /* inflated length prefix on slot 1 runs past the leaf */
    memcpy(v, fix, FIX_LEN);
    wr16(v, OFF_BLOB_257 + 2, 0xFFFF);
    CHECK(d2r_lng_open(&t, v, FIX_LEN) == D2R_LNG_OK);
    CHECK(get_slot(&t, 257, 1, &u16, &cch) == D2R_LNG_ERR_BAD_OFFSET);
    CHECK(get_slot(&t, 257, 2, &u16, &cch) == D2R_LNG_ERR_BAD_OFFSET);

    /* leaf declared smaller than its first count prefix */
    memcpy(v, fix, FIX_LEN);
    wr32(v, OFF_DE_2 + 4, 1);
    CHECK(d2r_lng_open(&t, v, FIX_LEN) == D2R_LNG_OK);
    CHECK(get_slot(&t, 2, 0, &u16, &cch) == D2R_LNG_ERR_BAD_OFFSET);

    /* the real-world all-empty block: 16 zero counts, declared size 32
     * — every slot NOT_FOUND, never an error */
    memcpy(v, fix, FIX_LEN);
    memset(v + OFF_BLOB_2, 0, 32);
    wr32(v, OFF_DE_2 + 4, 32);
    CHECK(d2r_lng_open(&t, v, FIX_LEN) == D2R_LNG_OK);
    for (uint32_t s = 0; s < 16; s++)
        CHECK(get_slot(&t, 2, s, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);

    /* views are borrowed, not copied: patch a body byte, re-decode */
    memcpy(v, fix, FIX_LEN);
    v[OFF_BLOB_1 + 2] = 'Z'; /* slot 0's only code unit */
    CHECK(d2r_lng_open(&t, v, FIX_LEN) == D2R_LNG_OK);
    CHECK(get_slot(&t, 1, 0, &u16, &cch) == D2R_LNG_OK);
    CHECK(cch == 1);
    CHECK(memcmp(u16, "Z", 2) == 0);
}

static void test_determinism(void) {
    d2r_lng a, b;
    static uint8_t da[16][2 * 16], db[16][2 * 16];
    static uint16_t ca[16], cb[16];
    CHECK(d2r_lng_open(&a, fix, fix_len) == D2R_LNG_OK);
    CHECK(d2r_lng_open(&b, fix, fix_len) == D2R_LNG_OK);
    for (int rep = 0; rep < 3; rep++) {
        for (uint32_t s = 0; s < 16; s++) {
            const void *u16 = NULL;
            CHECK(get_slot(&a, 1, s, &u16, &ca[s]) == D2R_LNG_OK);
            memcpy(da[s], u16, 2 * ca[s]);
            CHECK(get_slot(&b, 1, s, &u16, &cb[s]) == D2R_LNG_OK);
            memcpy(db[s], u16, 2 * cb[s]);
        }
        CHECK(memcmp(da, db, sizeof da) == 0);
        CHECK(memcmp(ca, cb, sizeof ca) == 0);
    }
}

/* ------------------------------------------------------------------ *
 * Real-evidence smoke (READ-ONLY; facts only, SKIP when absent)
 * ------------------------------------------------------------------ */

static void test_real_evidence(void) {
    static const char *cands[3] = {
        "priv/game/1.14d/D2.LNG",
        "../../priv/game/1.14d/D2.LNG",
        "/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/priv/game/1.14d/D2.LNG",
    };
    FILE *f = NULL;
    for (int i = 0; i < 3 && !f; i++) f = fopen(cands[i], "rb");
    if (!f) {
        puts("lng-rtstring real-evidence: SKIP (D2.LNG absent)");
        return;
    }
    static uint8_t buf[65536];
    size_t         got = fread(buf, 1, sizeof buf, f);
    fclose(f);

    d2r_lng t;
    int     rc = d2r_lng_open(&t, buf, got);
    if (rc != D2R_LNG_OK) {
        printf("lng-rtstring real-evidence: OPEN FAILED rc=%d (%s)\n", rc,
               d2r_lng_errstr(rc));
        failed++;
        return;
    }
    /* documented shape (docs/fleet/LNG_READER.md): 2 leaves, and NO
     * RT_STRING anywhere — the STRINGTABLE path serves other language
     * packs' LNG files, not the 1.14d D2.LNG */
    printf("lng-rtstring real-evidence: opened %zu bytes, %u leaves\n",
           got, d2r_lng_count(&t));
    CHECK(d2r_lng_count(&t) == 2);
    for (uint32_t i = 0; i < d2r_lng_count(&t); i++) {
        d2r_lng_entry e;
        CHECK(d2r_lng_at(&t, i, &e) == D2R_LNG_OK);
        CHECK(e.type != D2R_LNG_RT_STRING);
        printf("lng-rtstring real-evidence: leaf%u type=%u name=%u "
               "size=%u (facts only)\n",
               i, e.type, e.name, e.data_len);
    }
    {
        d2r_lng_entry e;
        CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 1, 0x409, &e) ==
              D2R_LNG_ERR_NOT_FOUND);
    }
    puts("lng-rtstring real-evidence: no RT_STRING in D2.LNG (as "
         "documented); recorded (facts only; no game bytes emitted)");
}

int main(void) {
    fill_block1();
    fill_block2();
    fill_block257();
    fix_len = build_resource_pe(fix, sizeof fix);
    if (fix_len != FIX_LEN) {
        printf("FAIL %s:%d: fixture builder\n", __FILE__, __LINE__);
        return 1;
    }
    test_open_and_find();
    test_full_block();
    test_partial_block();
    test_id_mapping();
    test_long_string();
    test_variants();
    test_determinism();
    test_real_evidence();
    if (failed != 0) {
        printf("runtime lng-rtstring: FAIL (%u of %u checks failed)\n",
               failed, failed + checks);
        return 1;
    }
    printf("runtime lng-rtstring: PASS (%u checks)\n", checks);
    return 0;
}
