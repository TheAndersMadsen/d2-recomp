/* d2r/font_tbl_test.c — authored-fixture tests for the font-TBL reader.
 *
 * Every fixture is BUILT here by an in-test writer (bit-exact per
 * docs/research/formats.md §6 + D2MOO D2CharStrc) — no Blizzard bytes:
 * real font .tbls live inside unextracted MPQs. Coverage: minimal
 * 1-glyph table, multi-glyph table with non-identity code->frame
 * indirection, duplicate codepoints (first wins), edge metrics
 * (width 0 — real fontexocet8.tbl ships those — width/height 255,
 * frame 0xFFFF, code 0), unsorted code order, header metadata
 * round-trips, text-width accumulation, NULL-argument handling,
 * impostor signatures (the real font\latin\ directory ships text-
 * format DEFAULT.TBL/FONTER.TBL files with .tbl extensions — they
 * must die on the magic check), truncation at EVERY byte offset
 * (aligned cuts are legitimate shorter tables — the format has no
 * record count; everything else is TRUNCATED), and a per-byte garble
 * sweep with per-byte expected outcomes.
 *
 * Compose-smoke (decoupling contract): a font record's frame reference
 * is resolved against an authored DC6 sheet through the real
 * d2r_dc6_parse + d2r_dc6_decode_frame API and the dimensions must
 * agree with the glyph record. dc6.c is NOT in the default %_test link
 * (the fleet Makefile pattern rule links font_tbl.c + address_space.c
 * only), so the parse entry point is redeclared weak: when the link
 * lacks dc6.c the smoke prints SKIP (proposal: DEPS_font_tbl :=
 * runtime/src/dc6.c turns it on for `make runtime`; it always runs in
 * this lane's direct gcc/clang builds).
 */
#include "d2r/font_tbl.h"
#include "d2r/dc6.h"

/* Weak redeclarations: they resolve to the real dc6.c definitions when
 * dc6.c is linked, to NULL otherwise. All three come from one module,
 * so gating on them together is one decision. No other dc6 symbol is
 * referenced. */
extern int d2r_dc6_parse(d2r_dc6 *out, const uint8_t *data, size_t len)
    __attribute__((weak));
extern long d2r_dc6_decode_frame(const d2r_dc6 *d, uint32_t frame_index,
                                 uint8_t *out_indices, size_t out_len)
    __attribute__((weak));
extern void d2r_dc6_free(d2r_dc6 *d) __attribute__((weak));

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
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

/* ------------------------------------------------------------------ *
 * Fixture writer (bit-exact font TBL encoder)
 * ------------------------------------------------------------------ */

#define MAX_GLYPHS 16
#define TBL_CAP    512

typedef struct {
    uint16_t code;
    uint8_t  width, height;
    uint16_t frame;
    uint8_t  present; /* authored value for record byte 5 */
} test_glyph;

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

/* Build "Woo!\x01" + header + records. Returns total length or 0 on
 * caller bug (capacity/overflow). Record unknown bytes are authored as
 * the values every real stock table carries (0, 1, 0, 0). */
static size_t build_tbl(uint8_t *b, size_t cap, const test_glyph *gl,
                        size_t n, uint16_t version, uint32_t locale,
                        uint8_t hdr_h, uint8_t hdr_w) {
    size_t i;
    if (n > MAX_GLYPHS ||
        D2R_FONT_TBL_HEADER_SIZE + n * D2R_FONT_TBL_GLYPH_SIZE > cap)
        return 0;

    b[0] = 'W'; b[1] = 'o'; b[2] = 'o'; b[3] = '!'; b[4] = 0x01;
    tw_u16(b, 4, version);
    tw_u32(b, 6, locale);
    b[10] = hdr_h;
    b[11] = hdr_w;
    for (i = 0; i < n; i++) {
        uint8_t *r = b + D2R_FONT_TBL_HEADER_SIZE +
                     i * D2R_FONT_TBL_GLYPH_SIZE;
        tw_u16(r, 0, gl[i].code);
        r[2] = 0;               /* unk02: 0 in stock tables             */
        r[3] = gl[i].width;
        r[4] = gl[i].height;
        r[5] = gl[i].present;
        tw_u16(r, 6, 0);        /* unk06: 0 in stock tables             */
        tw_u16(r, 8, gl[i].frame);
        tw_u32(r, 10, 0);       /* unk0a: 0 in stock tables             */
    }
    return D2R_FONT_TBL_HEADER_SIZE + n * D2R_FONT_TBL_GLYPH_SIZE;
}

/* ------------------------------------------------------------------ *
 * 1. minimal 1-glyph table
 * ------------------------------------------------------------------ */

static void test_single(void) {
    static uint8_t buf[TBL_CAP];
    d2r_font_tbl t;
    d2r_font_glyph g;
    test_glyph gl = { 'A', 12, 10, 0x41, 1 };
    size_t len = build_tbl(buf, sizeof buf, &gl, 1, 1, 0x01000000u, 10, 20);

    CHECK(len == D2R_FONT_TBL_HEADER_SIZE + D2R_FONT_TBL_GLYPH_SIZE);
    CHECK(d2r_font_tbl_open(&t, buf, len) == D2R_FONT_TBL_OK);
    CHECK(d2r_font_tbl_count(&t) == 1);
    CHECK(t.version == 1 && t.locale == 0x01000000u);
    CHECK(t.height == 10 && t.width == 20);

    CHECK(d2r_font_tbl_lookup(&t, 'A', &g) == D2R_FONT_TBL_OK);
    CHECK(g.code == 'A' && g.width == 12 && g.height == 10);
    CHECK(g.present == 1 && g.frame == 0x41 && g.index == 0);
    CHECK(d2r_font_tbl_lookup(&t, 'B', NULL) == D2R_FONT_TBL_ERR_NOT_FOUND);

    CHECK(d2r_font_tbl_at(&t, 0, &g) == D2R_FONT_TBL_OK);
    CHECK(g.code == 'A' && g.frame == 0x41);
    CHECK(d2r_font_tbl_at(&t, 1, NULL) == D2R_FONT_TBL_ERR_NOT_FOUND);

    /* header-only table: aligned, zero glyphs, valid */
    CHECK(d2r_font_tbl_open(&t, buf, D2R_FONT_TBL_HEADER_SIZE) ==
          D2R_FONT_TBL_OK);
    CHECK(d2r_font_tbl_count(&t) == 0);
    CHECK(d2r_font_tbl_lookup(&t, 'A', NULL) == D2R_FONT_TBL_ERR_NOT_FOUND);
    puts("font_tbl: minimal 1-glyph + header-only ok");
}

/* ------------------------------------------------------------------ *
 * 2. multi-glyph: indirection, duplicates, edge metrics, unsorted
 * ------------------------------------------------------------------ */

static void test_multi(void) {
    static uint8_t buf[TBL_CAP];
    d2r_font_tbl t;
    d2r_font_glyph g;
    /* deliberately NOT sorted, NOT identity-mapped: indirection is the
     * contract under test, stock identity is just a special case */
    static const test_glyph gl[] = {
        { 'z',   9, 14, 25,     1 }, /* code 0x7A -> frame 25           */
        { 0,     5, 14, 100,    1 }, /* code 0 (NUL) is legal data      */
        { 0xE9,  8, 14, 0x00E9, 1 }, /* é addressed by codepoint        */
        { 'z',  99, 14, 777,    1 }, /* duplicate code: FIRST wins      */
        { 'W',   0, 14, 3,      1 }, /* zero advance (real exocet8 has) */
        { 'X', 255, 255, 0xFFFF, 0 }, /* u8/u16 edge metrics, absent   */
        { 'i',   1,  0, 2,      1 }, /* zero height is legal data       */
    };
    size_t len = build_tbl(buf, sizeof buf, gl, 7, 1, 5, 15, 20);
    CHECK(d2r_font_tbl_open(&t, buf, len) == D2R_FONT_TBL_OK);
    CHECK(d2r_font_tbl_count(&t) == 7);
    CHECK(t.locale == 5);

    CHECK(d2r_font_tbl_lookup(&t, 'z', &g) == D2R_FONT_TBL_OK);
    CHECK(g.index == 0 && g.frame == 25 && g.width == 9);
    CHECK(d2r_font_tbl_lookup(&t, 0, &g) == D2R_FONT_TBL_OK);
    CHECK(g.frame == 100);
    CHECK(d2r_font_tbl_lookup(&t, 0xE9, &g) == D2R_FONT_TBL_OK);
    CHECK(g.frame == 0x00E9);
    CHECK(d2r_font_tbl_lookup(&t, 'W', &g) == D2R_FONT_TBL_OK);
    CHECK(g.width == 0);
    CHECK(d2r_font_tbl_lookup(&t, 'X', &g) == D2R_FONT_TBL_OK);
    CHECK(g.width == 255 && g.height == 255 && g.frame == 0xFFFF &&
          g.present == 0);
    CHECK(d2r_font_tbl_lookup(&t, 'i', &g) == D2R_FONT_TBL_OK);
    CHECK(g.height == 0 && g.width == 1);

    /* record order reaches the duplicate the lookup cannot */
    CHECK(d2r_font_tbl_at(&t, 3, &g) == D2R_FONT_TBL_OK);
    CHECK(g.code == 'z' && g.frame == 777 && g.width == 99);
    CHECK(d2r_font_tbl_at(&t, 7, NULL) == D2R_FONT_TBL_ERR_NOT_FOUND);

    /* metrics accumulation: 'z'(9) + missing(0) + 'W'(0) + 'X'(255) */
    {
        static const uint16_t s[] = { 'z', 'Q', 'W', 'X' };
        CHECK(d2r_font_tbl_text_width(&t, s, 4) == 9 + 0 + 0 + 255);
        CHECK(d2r_font_tbl_text_width(&t, NULL, 0) == 0);
        CHECK(d2r_font_tbl_text_width(&t, s, 1) == 9);
    }
    puts("font_tbl: multi-glyph indirection/dup/edge ok");
}

/* ------------------------------------------------------------------ *
 * 3. impostor signatures (real-world negatives + near-misses)
 * ------------------------------------------------------------------ */

static void test_impostors(void) {
    static uint8_t buf[TBL_CAP];
    d2r_font_tbl t;
    test_glyph gl = { 'A', 1, 2, 3, 1 };
    size_t len = build_tbl(buf, sizeof buf, &gl, 1, 1, 1, 1, 1);
    size_t i;

    CHECK(d2r_font_tbl_open(&t, buf, len) == D2R_FONT_TBL_OK);

    /* the two real text-format files shipped alongside the fonts in
     * font\latin\ — same extension, different format entirely */
    memcpy(buf, "#\r\n#", 4); /* DEFAULT.TBL: "#\r\n# 09 Name: ..."    */
    CHECK(d2r_font_tbl_open(&t, buf, len) == D2R_FONT_TBL_ERR_BAD_MAGIC);
    memcpy(buf, "0000", 4);     /* FONTER.TBL: "0000 00\r\n0000 01..."  */
    CHECK(d2r_font_tbl_open(&t, buf, len) == D2R_FONT_TBL_ERR_BAD_MAGIC);

    /* near-miss signatures: each single-byte spoof must die */
    {
        static const char near_sig[6][6] = {
            { 'W', 'o', 'o', '?', '\x01', 0 },
            { 'w', 'o', 'o', '!', '\x01', 0 },
            { 'W', '0', '0', '!', '\x01', 0 },
            { 'W', 'o', 'o', '!', ' ',   0 },
            { 'W', 'o', 'o', '!', '\x00', 0 },
            { 'W', 'o', 'o', '!', '\x02', 0 },
        };
        for (i = 0; i < 6; i++) {
            memcpy(buf, near_sig[i], 5);
            CHECK(d2r_font_tbl_open(&t, buf, len) ==
                  D2R_FONT_TBL_ERR_BAD_MAGIC);
        }
    }
    memcpy(buf, "Woo!\x01", 5);
    CHECK(d2r_font_tbl_open(&t, buf, len) == D2R_FONT_TBL_OK);
    puts("font_tbl: impostor/near-miss signatures rejected");
}

/* ------------------------------------------------------------------ *
 * 4. NULL / argument handling
 * ------------------------------------------------------------------ */

static void test_args(void) {
    static uint8_t buf[TBL_CAP];
    d2r_font_tbl t;
    d2r_font_glyph g;
    test_glyph gl = { 'A', 1, 2, 3, 1 };
    size_t len = build_tbl(buf, sizeof buf, &gl, 1, 1, 1, 1, 1);

    CHECK(d2r_font_tbl_open(NULL, buf, len) == D2R_FONT_TBL_ERR_ARG);
    CHECK(d2r_font_tbl_open(&t, NULL, 0) == D2R_FONT_TBL_ERR_TRUNCATED);
    CHECK(d2r_font_tbl_open(&t, NULL, 5) == D2R_FONT_TBL_ERR_ARG);
    CHECK(d2r_font_tbl_open(&t, buf, 0) == D2R_FONT_TBL_ERR_TRUNCATED);
    CHECK(d2r_font_tbl_open(&t, buf, len) == D2R_FONT_TBL_OK);

    CHECK(d2r_font_tbl_count(NULL) == 0);
    CHECK(d2r_font_tbl_at(NULL, 0, &g) == D2R_FONT_TBL_ERR_NOT_FOUND);
    CHECK(d2r_font_tbl_lookup(NULL, 'A', &g) == D2R_FONT_TBL_ERR_ARG);
    CHECK(d2r_font_tbl_lookup(&t, 'A', NULL) == D2R_FONT_TBL_OK);
    CHECK(d2r_font_tbl_text_width(NULL, NULL, 0) == -1);
    {
        static const uint16_t one[1] = { 'A' };
        CHECK(d2r_font_tbl_text_width(NULL, one, 1) == -1);
        CHECK(d2r_font_tbl_text_width(&t, NULL, 1) == -1);
    }
    /* error strings stay stable */
    CHECK(strcmp(d2r_font_tbl_errstr(D2R_FONT_TBL_OK), "ok") == 0);
    CHECK(strcmp(d2r_font_tbl_errstr(999), "unknown error") == 0);
    puts("font_tbl: NULL/argument handling ok");
}

/* ------------------------------------------------------------------ *
 * 5. truncation sweep — every cut, with per-cut expectations
 * ------------------------------------------------------------------ */

static void test_truncation(void) {
    static uint8_t buf[TBL_CAP];
    d2r_font_tbl t;
    static const test_glyph gl[MAX_GLYPHS] = {
        { 'A', 12, 10, 65, 1 }, { 'B', 7, 10, 66, 1 },
        { 'C', 9, 10, 67, 1 },  { 'D', 11, 10, 68, 1 },
    };
    size_t len = build_tbl(buf, sizeof buf, gl, 4, 1, 1, 10, 20);
    size_t cut;
    CHECK(len == 12 + 4 * 14);

    for (cut = 0; cut < len; cut++) {
        int rc = d2r_font_tbl_open(&t, buf, cut);
        if (cut < D2R_FONT_TBL_HEADER_SIZE ||
            (cut - D2R_FONT_TBL_HEADER_SIZE) % D2R_FONT_TBL_GLYPH_SIZE != 0) {
            CHECK(rc == D2R_FONT_TBL_ERR_TRUNCATED);
        } else {
            /* aligned cuts ARE valid shorter tables (the format has no
             * record-count field); the derived count must match the
             * cut exactly and past-the-end access must miss */
            CHECK(rc == D2R_FONT_TBL_OK);
            CHECK(d2r_font_tbl_count(&t) ==
                  (uint32_t)((cut - D2R_FONT_TBL_HEADER_SIZE) /
                             D2R_FONT_TBL_GLYPH_SIZE));
            CHECK(d2r_font_tbl_at(&t, d2r_font_tbl_count(&t), NULL) ==
                  D2R_FONT_TBL_ERR_NOT_FOUND);
        }
    }
    puts("font_tbl: truncation sweep (every byte offset) ok");
}

/* ------------------------------------------------------------------ *
 * 6. garble sweep — every byte, defined outcome, follow-ups safe
 * ------------------------------------------------------------------ */

static void test_garble(void) {
    static uint8_t buf[TBL_CAP], mut[TBL_CAP];
    d2r_font_tbl t;
    static const test_glyph gl[] = {
        { 'a', 6, 8, 97, 1 }, { 'b', 7, 8, 98, 1 },
    };
    size_t len = build_tbl(buf, sizeof buf, gl, 2, 1, 1, 8, 20);
    size_t i;
    CHECK(len == 12 + 2 * 14);

    for (i = 0; i < len; i++) {
        int rc;
        memcpy(mut, buf, len);
        mut[i] = (uint8_t)(mut[i] ^ 0xFF);
        rc = d2r_font_tbl_open(&t, mut, len);
        if (i < 5) {
            /* signature bytes: xor guarantees a mismatch */
            CHECK(rc == D2R_FONT_TBL_ERR_BAD_MAGIC);
        } else {
            /* header metadata and record payloads carry no structural
             * constraints: the table must stay openable and all
             * follow-ups must be safe (ASan/UBSan run this) */
            CHECK(rc == D2R_FONT_TBL_OK);
            (void)d2r_font_tbl_lookup(&t, 'a', NULL);
            (void)d2r_font_tbl_at(&t, 1, NULL);
            (void)d2r_font_tbl_count(&t);
            (void)d2r_font_tbl_text_width(&t, NULL, 0);
        }
    }

    /* fully garbled buffers of plausible length: defined code only */
    for (i = 0; i < 40; i++) {
        int rc;
        size_t k;
        for (k = 0; k < len; k++) mut[k] = (uint8_t)(k * 7u + i);
        rc = d2r_font_tbl_open(&t, mut, len);
        CHECK(rc == D2R_FONT_TBL_OK || rc == D2R_FONT_TBL_ERR_TRUNCATED ||
              rc == D2R_FONT_TBL_ERR_BAD_MAGIC);
        (void)d2r_font_tbl_at(&t, 0, NULL);
    }
    puts("font_tbl: garble sweep (every byte, defined codes) ok");
}

/* ------------------------------------------------------------------ *
 * 7. compose-smoke: font record -> authored DC6 frame, dims agree
 * ------------------------------------------------------------------ */

/* Tiny DC6 encoder (same wire format the dc6_test writer uses). */

typedef struct { uint8_t *buf; size_t len, cap; } vec;

static void vec_put(vec *v, const void *p, size_t n) {
    if (v->len + n > v->cap) {
        v->cap = (v->len + n) * 2 + 64;
        v->buf = realloc(v->buf, v->cap);
    }
    memcpy(v->buf + v->len, p, n);
    v->len += n;
}

static void vec_u32(vec *v, uint32_t x) {
    uint8_t b[4];
    unsigned i;
    for (i = 0; i < 4; i++) b[i] = (uint8_t)(x >> (8u * i));
    vec_put(v, b, sizeof b);
}

static void rle_line(vec *v, const uint8_t *row, uint32_t w) {
    uint32_t x;
    for (x = 0; x < w; x++) {
        vec_put(v, &(uint8_t){ 0x01 }, 1); /* 1-pixel opaque run */
        vec_put(v, &row[x], 1);
    }
    vec_put(v, &(uint8_t){ 0x80 }, 1); /* end of line */
}

static size_t build_dc6(uint8_t *out, size_t cap, const test_glyph *cells,
                        size_t n) {
    vec head = { NULL, 0, 0 }, data = { NULL, 0, 0 };
    size_t ptr_at, i, total;
    long *frame_at = calloc(n, sizeof(long));

    vec_u32(&head, 6);       /* version                              */
    vec_u32(&head, 1);       /* flags                                */
    vec_u32(&head, 1);       /* encoding                             */
    vec_u32(&head, 0);       /* termination                          */
    vec_u32(&head, 1);       /* directions                           */
    vec_u32(&head, (uint32_t)n);
    ptr_at = head.len;
    for (i = 0; i < n; i++) vec_u32(&head, 0); /* pointers, patched   */

    for (i = 0; i < n; i++) {
        uint32_t w = cells[i].width ? cells[i].width : 1;
        uint32_t h = cells[i].height ? cells[i].height : 1;
        uint32_t y;
        long count_at, rle_at;
        if (w > 32 || h > 32) { total = 0; goto fail; }
        frame_at[i] = (long)data.len;
        vec_u32(&data, 0);   /* flipped: bottom-up                   */
        vec_u32(&data, w);
        vec_u32(&data, h);
        vec_u32(&data, 0);   /* offset x                             */
        vec_u32(&data, 0);   /* offset y                             */
        vec_u32(&data, 0);   /* unknown                              */
        vec_u32(&data, 0);   /* next block                           */
        count_at = (long)data.len;
        vec_u32(&data, 0);   /* length, patched                      */
        rle_at = (long)data.len;
        for (y = h; y-- > 0;) { /* bottom-up storage order           */
            uint8_t row[32];
            uint32_t x;
            for (x = 0; x < w; x++)
                row[x] = (uint8_t)((i + 1u) * 16u + x + y);
            rle_line(&data, row, w);
        }
        {
            uint8_t b[4];
            uint32_t rle_len = (uint32_t)((long)data.len - rle_at);
            unsigned k;
            for (k = 0; k < 4; k++) b[k] = (uint8_t)(rle_len >> (8u * k));
            memcpy(data.buf + count_at, b, 4);
        }
        vec_put(&data, "\0\0\0", 3); /* frame terminator            */
    }

    total = head.len + data.len;
    if (total <= cap) {
        uint8_t *file = malloc(total);
        if (file == NULL) { total = 0; goto fail; }
        memcpy(file, head.buf, head.len);
        memcpy(file + head.len, data.buf, data.len);
        for (i = 0; i < n; i++) {
            uint32_t p = (uint32_t)(head.len + frame_at[i]);
            unsigned k;
            for (k = 0; k < 4; k++)
                file[ptr_at + i * 4 + k] = (uint8_t)(p >> (8u * k));
        }
        memcpy(out, file, total);
        free(file);
    } else {
        total = 0;
    }
fail:
    free(head.buf);
    free(data.buf);
    free(frame_at);
    return total;
}

static void test_compose(void) {
    /* Sheet: DC6 frames indexed BY FRAME; glyphs: font records with a
     * deliberately NON-identity code->frame mapping (stock fonts are
     * identity; indirection is the contract under test). Each glyph's
     * metrics must agree with the dimensions of the frame it names. */
    static const test_glyph sheet[3] = { /* indexed by frame number   */
        { 0, 12, 10, 0, 1 },            /* frame 0 is 12x10           */
        { 0,  7,  8, 0, 1 },            /* frame 1 is 7x8             */
        { 0, 16, 13, 0, 1 },            /* frame 2 is 16x13           */
    };
    static const test_glyph glyphs[3] = {
        { 'A',  7,  8, 1, 1 },          /* 'A' draws frame 1 (7x8)    */
        { 'B', 12, 10, 0, 1 },          /* 'B' draws frame 0 (12x10)  */
        { 'C', 16, 13, 2, 1 },          /* 'C' draws frame 2 (16x13)  */
    };
    static uint8_t tblbuf[TBL_CAP];
    static uint8_t dc6buf[4096];
    d2r_font_tbl t;
    size_t tlen = build_tbl(tblbuf, sizeof tblbuf, glyphs, 3, 1, 1, 13, 20);
    size_t dlen = build_dc6(dc6buf, sizeof dc6buf, sheet, 3);
    d2r_dc6 dc;
    int rc;
    uint32_t i;

    if (d2r_dc6_parse == NULL || d2r_dc6_decode_frame == NULL ||
        d2r_dc6_free == NULL) {
        puts("font_tbl compose-smoke: SKIP (dc6.c not in this link; "
             "proposal DEPS_font_tbl := runtime/src/dc6.c turns it on)");
        return;
    }
    CHECK(dlen != 0 && tlen != 0);

    /* The decoupling contract: the font handle works with NO sheet
     * loaded, and the sheet needs no font. Order proves independence. */
    CHECK(d2r_font_tbl_open(&t, tblbuf, tlen) == D2R_FONT_TBL_OK);
    rc = d2r_dc6_parse(&dc, dc6buf, dlen);
    CHECK(rc == D2R_DC6_OK);
    CHECK(dc.frame_count == 3);

    for (i = 0; i < 3; i++) {
        d2r_font_glyph g;
        uint8_t canvas[16 * 13];
        long pixels;
        CHECK(d2r_font_tbl_lookup(&t, glyphs[i].code, &g) ==
              D2R_FONT_TBL_OK);
        /* frame reference is in range of the paired sheet ... */
        CHECK(g.frame < dc.frame_count);
        /* ... and the glyph metrics agree with the referenced frame,
         * which the sheet really carries (not the record's slot) */
        CHECK(dc.frames[g.frame].width == sheet[g.frame].width);
        CHECK(dc.frames[g.frame].height == sheet[g.frame].height);
        CHECK(g.width == sheet[g.frame].width);
        CHECK(g.height == sheet[g.frame].height);
        /* the frame decodes to exactly the declared cell */
        pixels = d2r_dc6_decode_frame(&dc, g.frame, canvas,
                                      sizeof canvas);
        CHECK(pixels == (long)g.width * (long)g.height);
        CHECK(canvas[0] != 0); /* authored opaque pixels survive */
    }

    /* sheet freed first, font still readable: no ownership either way,
     * the font table never touches the DC6 lifetime */
    d2r_dc6_free(&dc);
    {
        d2r_font_glyph g;
        CHECK(d2r_font_tbl_lookup(&t, 'C', &g) == D2R_FONT_TBL_OK);
        CHECK(g.frame == 2);
    }
    puts("font_tbl compose-smoke: font record -> DC6 frame dims agree");
}

/* ------------------------------------------------------------------ *
 * main
 * ------------------------------------------------------------------ */

int main(void) {
    test_single();
    test_multi();
    test_impostors();
    test_args();
    test_truncation();
    test_garble();
    test_compose();
    if (failed != 0) {
        printf("runtime font_tbl: FAIL (%u of %u checks failed)\n",
               failed, failed + checks);
        return 1;
    }
    printf("runtime font_tbl: PASS (%u checks)\n", checks);
    return 0;
}
