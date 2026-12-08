/* d2r/lng_test.c — authored-fixture tests for the PE32 resource (language
 * DLL) reader.
 *
 * Every fixture is BUILT here by an in-test writer following the
 * tools/recomp/test_pe.py builder conventions (synthesized DOS/COFF/PE32
 * headers + one raw ".rsrc" section, payloads placed by RVA) — no
 * Blizzard bytes. The fixture tree carries the resource classes that
 * matter for language files: an RT_STRING block (STRINGTABLE slots),
 * an RT_RCDATA leaf reached through a NAMED (Unicode) tree entry, and an
 * RT_MESSAGETABLE with two id-ranged entries (ANSI + UTF-16LE).
 *
 * Coverage: open/count/at/find round-trips, message/string decoders,
 * UTF-16LE -> UTF-8 vectors (ASCII, Latin-1, CJK, surrogate pair, lone
 * surrogates, truncation), header rejections (bad MZ / bad PE sig /
 * PE32+ / wrong machine), no-resource and unreadable-directory
 * rejection, hostile trees (huge entry counts, directory cycle, leaf at
 * the wrong depth, unmappable payload), truncation at every byte offset
 * (defined codes only, exact validity threshold), a per-byte garble
 * sweep over the resource section, determinism, and NULL arguments.
 *
 * The priv/game/1.14d D2.LNG evidence file is walked read-only when
 * present (facts only: tree shape, ids, sizes — no game bytes emitted),
 * SKIP otherwise.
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
#define FIX_SPAN    0x800u /* .rsrc VirtualSize == SizeOfRawData       */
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
    size_t off = (size_t)(rva - FIX_RSRC_VA) + FIX_HDRS;
    memcpy(b + off, blob, n);
}

/* IMAGE_RESOURCE_DIRECTORY header + n entries (id/high-bit pairs). */
static void put_dir(uint8_t *b, uint32_t rva, const uint32_t *names,
                    const uint32_t *offs, uint32_t n, uint16_t nname) {
    uint32_t b16[4] = {0, 0, 0, 0};
    uint8_t  hdr[16];
    memcpy(hdr, b16, sizeof hdr);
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

/* Payload RVAs (see the map in build_resource_pe). */
#define RVA_STR_DIR   0x1030u
#define RVA_STR_NAME  0x1090u
#define RVA_STR_DATA  0x10C0u /* data entry */
#define RVA_STR_BLOB  0x1200u /* STRINGTABLE payload */

#define RVA_RCD_DIR   0x1050u
#define RVA_RCD_LANG  0x10D0u
#define RVA_RCD_DATA  0x1110u
#define RVA_RCD_BLOB  0x13C0u
#define RVA_NAME_RAW  0x11A0u /* inline UTF-16 name L"Raw" */

#define RVA_MSG_DIR   0x1070u
#define RVA_MSG_LANG  0x1130u
#define RVA_MSG_DATA  0x1150u /* data entry */
#define RVA_MSG_BLOB  0x1300u /* MESSAGE_RESOURCE_DATA payload */

/* The last file byte any tree-referenced payload reaches, plus one
 * (RCDATA payload at file 0x7C0..0x7CE): prefixes shorter than this cut
 * a declared extent the tree walks. Unused raw tails beyond it are
 * padding as far as resource reading is concerned. */
#define FIX_MIN_OK    0x7CEu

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
        size_t o = 0x58; /* coff(0x44) + 4 + 20? -> 0x58 is opt start */
        wr16(b, o + 0, 0x010B);      /* PE32 magic                   */
        wr32(b, o + 16, 0);          /* AddressOfEntryPoint: none    */
        wr32(b, o + 20, 0x1000);     /* BaseOfCode                   */
        wr32(b, o + 28, 0x00400000); /* ImageBase                    */
        wr32(b, o + 32, 0x1000);     /* SectionAlignment             */
        wr32(b, o + 36, 0x200);      /* FileAlignment                */
        wr32(b, o + 56, 0x2000);     /* SizeOfImage                  */
        wr32(b, o + 60, FIX_HDRS);   /* SizeOfHeaders                */
        wr16(b, o + 68, 2);          /* Subsystem GUI                */
        wr16(b, o + 70, 0);          /* DllCharacteristics           */
        wr32(b, o + 92, 16);         /* NumberOfRvaAndSizes          */
        /* data directory [2] = resource directory                    */
        wr32(b, o + 96 + 8 * 2 + 0, FIX_RSRC_VA);
        wr32(b, o + 96 + 8 * 2 + 4, 0x1C0); /* dir extent: tree only */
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

    /* ---- resource tree ---- */
    {
        const uint32_t rnames[3] = {6, 10, 11};
        const uint32_t roffs[3] = {0x80000000u | (RVA_STR_DIR - FIX_RSRC_VA),
                                   0x80000000u | (RVA_RCD_DIR - FIX_RSRC_VA),
                                   0x80000000u | (RVA_MSG_DIR - FIX_RSRC_VA)};
        put_dir(b, FIX_RSRC_VA, rnames, roffs, 3, 0);

        const uint32_t s1n[1] = {1};
        const uint32_t s1o[1] = {0x80000000u | (RVA_STR_NAME - FIX_RSRC_VA)};
        put_dir(b, RVA_STR_DIR, s1n, s1o, 1, 0);
        {
            const uint32_t n[1] = {0x409};
            const uint32_t o[1] = {RVA_STR_DATA - FIX_RSRC_VA};
            put_dir(b, RVA_STR_NAME, n, o, 1, 0);
        }
        put_data_entry(b, RVA_STR_DATA, RVA_STR_BLOB, 48, 0);

        /* RT_RCDATA through a NAMED (Unicode) tree entry */
        {
            const uint32_t n[1] = {0x80000000u | (RVA_NAME_RAW - FIX_RSRC_VA)};
            const uint32_t o[1] = {0x80000000u | (RVA_RCD_LANG - FIX_RSRC_VA)};
            put_dir(b, RVA_RCD_DIR, n, o, 1, 1);
            const uint32_t ln[1] = {0x409};
            const uint32_t lo[1] = {RVA_RCD_DATA - FIX_RSRC_VA};
            put_dir(b, RVA_RCD_LANG, ln, lo, 1, 0);
            put_data_entry(b, RVA_RCD_DATA, RVA_RCD_BLOB, 14, 1252);
            uint8_t nm[8];
            wr16(nm, 0, 3);
            nm[2] = 'R'; nm[3] = 0; nm[4] = 'a'; nm[5] = 0;
            nm[6] = 'w'; nm[7] = 0;
            put(b, RVA_NAME_RAW, nm, sizeof nm);
        }

        /* RT_MESSAGETABLE with one id block of two entries */
        {
            const uint32_t n[1] = {1};
            const uint32_t o[1] = {0x80000000u | (RVA_MSG_LANG - FIX_RSRC_VA)};
            put_dir(b, RVA_MSG_DIR, n, o, 1, 0);
            const uint32_t ln[1] = {0x409};
            const uint32_t lo[1] = {RVA_MSG_DATA - FIX_RSRC_VA};
            put_dir(b, RVA_MSG_LANG, ln, lo, 1, 0);
            put_data_entry(b, RVA_MSG_DATA, RVA_MSG_BLOB, 52, 0);
        }

        /* ---- payloads ---- */
        {
            /* STRINGTABLE: slot 0 L"Alpha", slot 1 empty, slot 2
             * L"\x03B2ta", slots 3..15 empty. */
            uint8_t st[48];
            size_t  p = 0;
            memset(st, 0, sizeof st);
            st[p] = 5; p += 2;
            for (const char *c = "Alpha"; *c; c++) {
                st[p] = (uint8_t)*c;
                p += 2;
            }
            p += 2; /* slot 1: cch = 0 */
            st[p] = 3; p += 2;
            wr16(st, p, 0x03B2); p += 2;
            st[p] = 't'; p += 2;
            st[p] = 'a'; p += 2;
            put(b, RVA_STR_BLOB, st, sizeof st);
        }
        {
            /* MESSAGE_RESOURCE_DATA: ids 0xEFFF0001..2; ANSI + UTF-16 */
            uint8_t mt[52];
            memset(mt, 0, sizeof mt);
            wr32(mt, 0, 1);                       /* NumberOfBlocks   */
            wr32(mt, 4, 0xEFFF0001u);             /* LowId            */
            wr32(mt, 8, 0xEFFF0002u);             /* HighId           */
            wr32(mt, 12, 0x10);                   /* OffsetToEntries  */
            wr16(mt, 0x10 + 0, 12);               /* entry len        */
            wr16(mt, 0x10 + 2, 0);                /* ANSI             */
            memcpy(mt + 0x10 + 4, "Hello\r\n\0", 8);
            wr16(mt, 0x1C + 0, 12);               /* entry len        */
            wr16(mt, 0x1C + 2, 1);                /* UTF-16LE         */
            wr16(mt, 0x1C + 4, 'W');
            wr16(mt, 0x1C + 6, '\r');
            wr16(mt, 0x1C + 8, '\n');
            wr16(mt, 0x1C + 10, 0);
            put(b, RVA_MSG_BLOB, mt, sizeof mt);
        }
        put(b, RVA_RCD_BLOB, "RCDATA-PAYLOAD", 14);
    }
    return FIX_LEN;
}

/* ------------------------------------------------------------------ *
 * Cases
 * ------------------------------------------------------------------ */

static uint8_t  fix[FIX_LEN];
static size_t   fix_len;

/* open + basic round-trips on the good fixture */
static void test_open_and_roundtrip(void) {
    d2r_lng t;
    CHECK(d2r_lng_open(&t, fix, fix_len) == D2R_LNG_OK);
    CHECK(d2r_lng_count(&t) == 3);
    CHECK(t.rsrc_rva == FIX_RSRC_VA);
    CHECK(t.rsrc_size == 0x1C0);
    CHECK(t.nsections == 1);
    CHECK(d2r_lng_count(NULL) == 0);

    d2r_lng_entry e;
    CHECK(d2r_lng_at(&t, 0, &e) == D2R_LNG_OK);
    CHECK(e.type == D2R_LNG_RT_STRING);
    CHECK(e.name == 1);
    CHECK(e.name_utf16 == NULL);
    CHECK(e.lang == 0x409);
    CHECK(e.data_len == 48);
    CHECK(e.codepage == 0);
    CHECK(d2r_lng_at(&t, 1, &e) == D2R_LNG_OK);
    CHECK(e.type == D2R_LNG_RT_RCDATA);
    CHECK(e.name == 0 && e.name_utf16 != NULL && e.name_cch == 3);
    {
        char utf8[16];
        CHECK(d2r_lng_utf8(e.name_utf16, e.name_cch, utf8, sizeof utf8) ==
              D2R_LNG_OK);
        CHECK_STR(utf8, "Raw");
    }
    CHECK(e.lang == 0x409);
    CHECK(e.data_len == 14 && e.codepage == 1252);
    CHECK(memcmp(e.data, "RCDATA-PAYLOAD", 14) == 0);
    CHECK(d2r_lng_at(&t, 2, &e) == D2R_LNG_OK);
    CHECK(e.type == D2R_LNG_RT_MESSAGETABLE);
    CHECK(e.name == 1 && e.lang == 0x409 && e.data_len == 52);

    CHECK(d2r_lng_at(&t, 3, &e) == D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_at(&t, 0xFFFFFFFFu, &e) == D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_at(&t, 0, NULL) == D2R_LNG_OK); /* NULL out allowed */
    CHECK(d2r_lng_at(NULL, 0, &e) == D2R_LNG_ERR_ARG);

    /* find: the FindResourceA shape */
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 1, 0x409, &e) == D2R_LNG_OK);
    CHECK(e.data_len == 48);
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_MESSAGETABLE, 1, 0x409, NULL) ==
          D2R_LNG_OK);
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_ACCELERATOR, 1, 0x409, &e) ==
          D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 2, 0x409, &e) ==
          D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 1, 0x407, &e) ==
          D2R_LNG_ERR_NOT_FOUND);
    /* the RCDATA leaf hangs under a NAME level, never an ID search */
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_RCDATA, 1, 0x409, &e) ==
          D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_find(NULL, 6, 1, 0x409, &e) == D2R_LNG_ERR_ARG);
}

static void test_decoders(void) {
    d2r_lng t;
    d2r_lng_entry e;
    CHECK(d2r_lng_open(&t, fix, fix_len) == D2R_LNG_OK);

    /* RT_STRING slots */
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_STRING, 1, 0x409, &e) == D2R_LNG_OK);
    const void *u16 = NULL;
    uint16_t    cch = 0;
    CHECK(d2r_lng_string(&t, &e, 0, &u16, &cch) == D2R_LNG_OK);
    CHECK(cch == 5);
    {
        char utf8[32];
        CHECK(d2r_lng_utf8(u16, cch, utf8, sizeof utf8) == D2R_LNG_OK);
        CHECK_STR(utf8, "Alpha");
    }
    CHECK(d2r_lng_string(&t, &e, 1, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_string(&t, &e, 2, &u16, &cch) == D2R_LNG_OK);
    CHECK(cch == 3);
    {
        char utf8[8];
        CHECK(d2r_lng_utf8(u16, cch, utf8, sizeof utf8) == D2R_LNG_OK);
        CHECK(memcmp(utf8, "\xCE\xB2ta", 5) == 0); /* U+03B2 in UTF-8 */
    }
    CHECK(d2r_lng_string(&t, &e, 15, &u16, &cch) == D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_string(&t, &e, 16, &u16, &cch) == D2R_LNG_ERR_ARG);
    CHECK(d2r_lng_string(&t, &e, 0, NULL, NULL) == D2R_LNG_OK);
    CHECK(d2r_lng_string(NULL, &e, 0, &u16, &cch) == D2R_LNG_ERR_ARG);

    /* RT_MESSAGETABLE ids */
    CHECK(d2r_lng_find(&t, D2R_LNG_RT_MESSAGETABLE, 1, 0x409, &e) ==
          D2R_LNG_OK);
    const void *txt = NULL;
    uint32_t    tlen = 0, tflags = 99;
    CHECK(d2r_lng_msg(&t, &e, 0xEFFF0001u, &txt, &tlen, &tflags) ==
          D2R_LNG_OK);
    CHECK(tflags == 0);
    CHECK(tlen == 7);
    CHECK(memcmp(txt, "Hello\r\n", 7) == 0);
    CHECK(d2r_lng_msg(&t, &e, 0xEFFF0002u, &txt, &tlen, &tflags) ==
          D2R_LNG_OK);
    CHECK(tflags == 1);
    CHECK(tlen == 6); /* trailing NUL code unit trimmed */
    CHECK(memcmp(txt, "W\0\r\0\n\0", 6) == 0);
    {
        char utf8[16];
        CHECK(d2r_lng_utf8(txt, tlen / 2, utf8, sizeof utf8) == D2R_LNG_OK);
        CHECK_STR(utf8, "W\r\n");
    }
    CHECK(d2r_lng_msg(&t, &e, 0xEFFF0003u, &txt, &tlen, &tflags) ==
          D2R_LNG_ERR_NOT_FOUND);
    CHECK(d2r_lng_msg(&t, &e, 0xFFFFFFFFu, NULL, NULL, NULL) ==
          D2R_LNG_ERR_NOT_FOUND);
    {
        d2r_lng_entry foreign;
        memset(&foreign, 0, sizeof foreign);
        CHECK(d2r_lng_msg(&t, &foreign, 1, &txt, &tlen, &tflags) ==
              D2R_LNG_ERR_ARG); /* provenance: not from this handle */
    }
}

static void test_utf8_vectors(void) {
    char out[32];
    /* ASCII passthrough + every multibyte width + a surrogate pair */
    struct {
        const uint16_t in[4];
        size_t         cch;
        const char    *want;
        size_t         want_len;
        int            rc;
    } v[] = {
        {{0x0041, 0}, 1, "A", 1, D2R_LNG_OK},
        {{0x00E9, 0}, 1, "\xC3\xA9", 2, D2R_LNG_OK},
        {{0x4E2D, 0}, 1, "\xE4\xB8\xAD", 3, D2R_LNG_OK},
        {{0xD83D, 0xDE38, 0}, 2, "\xF0\x9F\x98\xB8", 4, D2R_LNG_OK},
        {{0x0000, 0}, 1, "", 0, D2R_LNG_OK},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        memset(out, '!', sizeof out);
        CHECK(d2r_lng_utf8(v[i].in, v[i].cch, out, sizeof out) == v[i].rc);
        CHECK(strlen(out) == v[i].want_len);
        CHECK(memcmp(out, v[i].want, v[i].want_len) == 0);
    }
    /* lone surrogates are rejected */
    {
        const uint16_t hi[1] = {0xD83D};
        const uint16_t lo[1] = {0xDE38};
        const uint16_t bad[2] = {0xD83D, 0x0041};
        CHECK(d2r_lng_utf8(hi, 1, out, sizeof out) == D2R_LNG_ERR_ARG);
        CHECK(d2r_lng_utf8(lo, 1, out, sizeof out) == D2R_LNG_ERR_ARG);
        CHECK(d2r_lng_utf8(bad, 2, out, sizeof out) == D2R_LNG_ERR_ARG);
        CHECK(d2r_lng_utf8(NULL, 1, out, sizeof out) == D2R_LNG_ERR_ARG);
        CHECK(d2r_lng_utf8(hi, 1, NULL, 8) == D2R_LNG_ERR_ARG);
    }
    /* truncation: maximal whole-character prefix + NUL, never overflow */
    {
        const uint16_t s[3] = {0x4E2D, 0x4E2D, 0x4E2D};
        for (size_t cap = 1; cap <= 10; cap++) {
            size_t want = 3 * ((cap - 1) / 3); /* whole chars that fit */
            memset(out, '!', sizeof out);
            int rc = d2r_lng_utf8(s, 3, out, cap);
            CHECK(rc == (cap >= 10 ? D2R_LNG_OK : D2R_LNG_ERR_TRUNCATED));
            CHECK(strlen(out) == want);
            CHECK(memcmp(out, "\xE4\xB8\xAD\xE4\xB8\xAD\xE4\xB8\xAD",
                         want) == 0);
        }
    }
}

/* Rebuild helpers: patch the fixture and observe the failure code. */
static int open_var(const uint8_t *b, size_t len, d2r_lng *t) {
    return d2r_lng_open(t, b, len);
}

static void test_rejections(void) {
    d2r_lng t;
    uint8_t v[FIX_LEN];

    CHECK(open_var(fix, 0x10, &t) == D2R_LNG_ERR_TRUNCATED);
    CHECK(open_var(NULL, FIX_LEN, &t) == D2R_LNG_ERR_ARG);
    CHECK(open_var(fix, FIX_LEN, NULL) == D2R_LNG_ERR_ARG);
    /* empty buffer with NULL base stays ARG (like tbl) */
    CHECK(open_var(fix, 0, &t) == D2R_LNG_ERR_ARG);

    memcpy(v, fix, FIX_LEN);
    v[0] = 'X'; /* bad MZ */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_IMAGE);

    memcpy(v, fix, FIX_LEN);
    v[0x41] = 'X'; /* bad PE signature */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_IMAGE);

    memcpy(v, fix, FIX_LEN);
    wr32(v, 0x3C, 0x00FF0000u); /* e_lfanew far past the end */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_TRUNCATED);

    memcpy(v, fix, FIX_LEN);
    wr16(v, 0x44, 0x8664); /* x64 machine */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_IMAGE);

    memcpy(v, fix, FIX_LEN);
    wr16(v, 0x58, 0x020B); /* PE32+ magic */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_IMAGE);

    memcpy(v, fix, FIX_LEN);
    wr16(v, 0x46, 200); /* section count beyond the cap */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_IMAGE);

    memcpy(v, fix, FIX_LEN);
    wr32(v, 0x58 + 96 + 16, 0); /* data dir [2] RVA = 0: no resources */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_NO_RESOURCE);

    memcpy(v, fix, FIX_LEN);
    wr32(v, 0x58 + 96 + 16 + 4, 0); /* dir RVA without extent */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_IMAGE);

    memcpy(v, fix, FIX_LEN);
    wr32(v, 0x58 + 96 + 16, 0x00900000u); /* dir outside the file */
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_IMAGE);
}

static void test_hostile_trees(void) {
    d2r_lng t;
    uint8_t v[FIX_LEN];

    /* root claims 0xFFFF id entries: the entry array overflows .rsrc */
    memcpy(v, fix, FIX_LEN);
    wr16(v, FIX_HDRS + 14, 0xFFFF);
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_OFFSET);

    /* directory cycle: the STRING type dir points back at the root */
    memcpy(v, fix, FIX_LEN);
    wr32(v, (size_t)(RVA_STR_DIR - FIX_RSRC_VA) + FIX_HDRS + 16 + 4,
         0x80000000u);
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_TREE);

    /* leaf hanging off the root (a data entry at type level) */
    memcpy(v, fix, FIX_LEN);
    wr32(v, FIX_HDRS + 16 + 4, RVA_STR_DATA - FIX_RSRC_VA);
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_TREE);

    /* unmappable payload RVA */
    memcpy(v, fix, FIX_LEN);
    wr32(v, (size_t)(RVA_STR_DATA - FIX_RSRC_VA) + FIX_HDRS, 0x00900000u);
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_OFFSET);

    /* payload spilling past SizeOfHeaders from inside the header region */
    memcpy(v, fix, FIX_LEN);
    wr32(v, (size_t)(RVA_STR_DATA - FIX_RSRC_VA) + FIX_HDRS, 0x3F0);
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_OFFSET);

    /* subdirectory offset outside the .rsrc extent */
    memcpy(v, fix, FIX_LEN);
    wr32(v, (size_t)(RVA_STR_DIR - FIX_RSRC_VA) + FIX_HDRS + 16 + 4,
         0x80000000u | (FIX_SPAN - 8));
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_OFFSET);

    /* garbage UTF-16 name length runs past the directory extent */
    memcpy(v, fix, FIX_LEN);
    wr32(v, (size_t)(RVA_RCD_DIR - FIX_RSRC_VA) + FIX_HDRS + 16 + 0,
         0x80000000u | (RVA_NAME_RAW - FIX_RSRC_VA));
    wr16(v, (size_t)(RVA_NAME_RAW - FIX_RSRC_VA) + FIX_HDRS, 0xFFF0);
    CHECK(open_var(v, FIX_LEN, &t) == D2R_LNG_ERR_BAD_OFFSET);
}

static void test_truncation_sweep(void) {
    d2r_lng t;
    /* every strict prefix shorter than the last declared extent must be
     * rejected with a defined code; the tail (padding) is free to open */
    for (size_t len = 0; len < FIX_MIN_OK; len++) {
        int rc = open_var(fix, len, &t);
        CHECK(rc != D2R_LNG_OK);
        CHECK(rc >= D2R_LNG_ERR_ARG && rc <= D2R_LNG_ERR_NOT_FOUND);
    }
    for (size_t len = FIX_MIN_OK; len <= fix_len; len++) {
        CHECK(open_var(fix, len, &t) == D2R_LNG_OK);
        CHECK(d2r_lng_count(&t) == 3);
    }
}

static void test_garble_sweep(void) {
    d2r_lng t;
    uint8_t v[FIX_LEN];
    /* flip every resource-section byte; the result must always be a
     * defined code, and an OK result must still count a sane tree */
    for (size_t i = FIX_HDRS; i < FIX_LEN; i++) {
        memcpy(v, fix, FIX_LEN);
        v[i] = (uint8_t)~v[i];
        int rc = open_var(v, FIX_LEN, &t);
        CHECK(rc == D2R_LNG_OK ||
              (rc >= D2R_LNG_ERR_ARG && rc <= D2R_LNG_ERR_NOT_FOUND));
        if (rc == D2R_LNG_OK) CHECK(d2r_lng_count(&t) <= 3);
    }
}

static void test_determinism(void) {
    d2r_lng a, b;
    CHECK(d2r_lng_open(&a, fix, fix_len) == D2R_LNG_OK);
    for (int rep = 0; rep < 3; rep++) {
        CHECK(d2r_lng_open(&b, fix, fix_len) == D2R_LNG_OK);
        CHECK(d2r_lng_count(&a) == d2r_lng_count(&b));
        for (uint32_t i = 0; i < d2r_lng_count(&a); i++) {
            d2r_lng_entry ea, eb;
            CHECK(d2r_lng_at(&a, i, &ea) == D2R_LNG_OK);
            CHECK(d2r_lng_at(&b, i, &eb) == D2R_LNG_OK);
            CHECK(memcmp(&ea, &eb, sizeof ea) == 0);
        }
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
    FILE  *f = NULL;
    for (int i = 0; i < 3 && !f; i++) f = fopen(cands[i], "rb");
    if (!f) {
        puts("lng real-evidence: SKIP (D2.LNG absent)");
        return;
    }
    static uint8_t buf[65536];
    size_t         got = fread(buf, 1, sizeof buf, f);
    fclose(f);

    d2r_lng t;
    int     rc = d2r_lng_open(&t, buf, got);
    if (rc != D2R_LNG_OK) {
        printf("lng real-evidence: OPEN FAILED rc=%d (%s)\n", rc,
               d2r_lng_errstr(rc));
        failed++;
        return;
    }
    printf("lng real-evidence: opened %zu bytes, %u resource leaves\n",
           got, d2r_lng_count(&t));
    CHECK(d2r_lng_count(&t) == 2);

    d2r_lng_entry e;
    CHECK(d2r_lng_at(&t, 0, &e) == D2R_LNG_OK);
    printf("lng real-evidence: leaf0 type=%u name=%u lang=0x%04x "
           "size=%u codepage=%u\n",
           e.type, e.name, e.lang, e.data_len, e.codepage);
    CHECK(e.type == D2R_LNG_RT_ACCELERATOR);
    CHECK(e.name == 100);
    CHECK(e.lang == 0x409);
    CHECK(e.data_len == 8);
    {
        static const uint8_t accel[8] = {0x93, 0x00, 0x58, 0x00,
                                         0xA4, 0x9C, 0x00, 0x00};
        CHECK(memcmp(e.data, accel, sizeof accel) == 0);
    }

    CHECK(d2r_lng_at(&t, 1, &e) == D2R_LNG_OK);
    printf("lng real-evidence: leaf1 type=%u name=%u lang=0x%04x "
           "size=%u codepage=%u\n",
           e.type, e.name, e.lang, e.data_len, e.codepage);
    CHECK(e.type == D2R_LNG_RT_MESSAGETABLE);
    CHECK(e.name == 1);
    CHECK(e.lang == 0x409);
    CHECK(e.data_len == 0x134);

    /* message ids 0xEFFF0001..8: lengths and ANSI flags only (facts);
     * string content is never emitted */
    {
        static const uint32_t want_len[8] = {24, 46, 31, 35, 28, 25, 24, 25};
        for (uint32_t id = 0xEFFF0001u; id <= 0xEFFF0008u; id++) {
            const void *txt = NULL;
            uint32_t    tlen = 0, tflags = 0;
            CHECK(d2r_lng_msg(&t, &e, id, &txt, &tlen, &tflags) ==
                  D2R_LNG_OK);
            CHECK(tflags == 0);
            CHECK(tlen == want_len[id - 0xEFFF0001u]);
            const uint8_t *p = txt;
            for (uint32_t k = 0; k < tlen; k++)
                CHECK(p[k] == '\r' || p[k] == '\n' ||
                      (p[k] >= 0x20 && p[k] < 0x7F));
        }
        puts("lng real-evidence: message ids 0xEFFF0001..0xEFFF0008 "
             "verified (lengths/flags; content withheld)");
    }
    puts("lng real-evidence: recorded (facts only; no game bytes emitted)");
}

int main(void) {
    fix_len = build_resource_pe(fix, sizeof fix);
    if (fix_len != FIX_LEN) {
        printf("FAIL %s:%d: fixture builder\n", __FILE__, __LINE__);
        return 1;
    }
    test_open_and_roundtrip();
    test_decoders();
    test_utf8_vectors();
    test_rejections();
    test_hostile_trees();
    test_truncation_sweep();
    test_garble_sweep();
    test_determinism();
    test_real_evidence();
    if (failed != 0) {
        printf("runtime lng: FAIL (%u of %u checks failed)\n", failed,
               failed + checks);
        return 1;
    }
    printf("runtime lng: PASS (%u checks)\n", checks);
    return 0;
}
