/* d2r/font_raster_test.c — authored-fixture tests for the text raster.
 *
 * Every fixture is BUILT here (font .tbl writer + DC6 sheet writer, both
 * bit-exact per docs/research/formats.md) — no Blizzard bytes. The pixel
 * expectations are HAND-DERIVED from the fixture tables in this comment:
 *
 *   sheet frames (row-major, 0x00 = transparent):
 *     frame 0 (2x2): 11 12 / 13 14
 *     frame 1 (3x2): 21 00 23 / 00 25 26          <- 'A'
 *     frame 2 (2x3): 31 32 / 00 34 / 35 00        <- 'B'
 *   font records:  code  adv  h  present  frame
 *     'A' 0x41  adv 4  h 2  1  1        'B' 0x42  adv 3  h 3  1  2
 *     'W' 0x57  adv 0  h 2  1  0        'M' 0x4D  adv 1  h 1  1  0
 *     'X' 0x58  adv 5  h 2  0  9   (present=0 AND frame OOR -> miss)
 *
 *   render "AB" at (2,1) on a 10x6 surface (pitch 12, bg 0x77):
 *     row1:  . . 21 . 23 . 31 32 . .
 *     row2:  . . . 25 26 . . 34 . .
 *     row3:  . . . . . . 35 . . .
 *
 * Coverage: exact render bytes, edge clipping (negative, right, bottom,
 * top, fully outside), transparency preserved (and punch-through when
 * transparency is disabled), shift + custom remaps (including
 * opaque-to-transparent_index still written — raster contract),
 * measure/render agreement, empty string, ascii wrapper, unknown-glyph
 * fallback (SKIP and STOP, present=0, frame OOR), zero-advance glyphs,
 * record/frame dim mismatch (the frame is the truth; ERR_SCRATCH when
 * the caller's canvas is short), surface validation, NULL args,
 * determinism, and fuzz-lite: per-byte truncation + garble of BOTH the
 * font table and the sheet never crash and only produce defined
 * outcomes. MISS_FALLBACK (the game's miss semantics, RENDER_SWEEP_264
 * oracle): miss -> record 31 drawn with its own advance byte, continue;
 * equivalence with drawing 0x1F directly, measure agreement, degrade to
 * SKIP when record 31 is unresolvable, clipped fallback draws, policy
 * distinctness.
 */
#include "d2r/font_raster.h"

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

#define BG 0x77
#define SW 10u /* surface width  */
#define SH 6u  /* surface height */
#define SP 12u /* surface pitch  */

/* ------------------------------------------------------------------ *
 * Fixture writer: font .tbl
 * ------------------------------------------------------------------ */

typedef struct {
    uint16_t code;
    uint8_t  width, height;
    uint16_t frame;
    uint8_t  present;
} t_glyph;

static void tw_u16(uint8_t *b, size_t off, uint16_t v) {
    b[off] = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)(v >> 8);
}

static size_t build_tbl(uint8_t *b, size_t cap, const t_glyph *gl, size_t n) {
    size_t i;
    if (12u + n * 14u > cap) return 0;
    b[0] = 'W'; b[1] = 'o'; b[2] = 'o'; b[3] = '!'; b[4] = 0x01;
    tw_u16(b, 4, 1);           /* version                              */
    b[6] = 0x00; b[7] = 0x00; b[8] = 0x00; b[9] = 0x01; /* locale      */
    b[10] = 10;                /* header height                        */
    b[11] = 20;                /* header width                         */
    for (i = 0; i < n; i++) {
        uint8_t *r = b + 12 + i * 14;
        tw_u16(r, 0, gl[i].code);
        r[2] = 0;
        r[3] = gl[i].width;
        r[4] = gl[i].height;
        r[5] = gl[i].present;
        r[6] = 0; r[7] = 0;
        tw_u16(r, 8, gl[i].frame);
        r[10] = 0; r[11] = 0; r[12] = 0; r[13] = 0;
    }
    return 12 + n * 14;
}

/* ------------------------------------------------------------------ *
 * Fixture writer: DC6 sheet (bottom-up rows, proper RLE runs)
 * ------------------------------------------------------------------ */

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

typedef struct { uint32_t w, h; const uint8_t *px; } t_frame; /* row-major */

static void rle_row(vec *v, const uint8_t *row, uint32_t w) {
    uint32_t x = 0;
    while (x < w) {
        uint32_t run = 1;
        while (x + run < w && run < 127 &&
               (row[x] == 0) == (row[x + run] == 0))
            run++;
        if (row[x] == 0) {
            uint8_t b = (uint8_t)(0x80u | run);
            vec_put(v, &b, 1);
        } else {
            uint8_t b = (uint8_t)run;
            vec_put(v, &b, 1);
            vec_put(v, row + x, run);
        }
        x += run;
    }
    { uint8_t end = 0x80; vec_put(v, &end, 1); }
}

/* Returns total length or 0. Frame pixels come verbatim from t_frame. */
static size_t build_dc6(uint8_t *out, size_t cap, const t_frame *fr,
                        size_t n) {
    vec head = { NULL, 0, 0 }, data = { NULL, 0, 0 };
    size_t ptr_at, i, total = 0;
    long *frame_at = calloc(n, sizeof(long));

    vec_u32(&head, 6);  /* version                                     */
    vec_u32(&head, 1);  /* flags                                       */
    vec_u32(&head, 1);  /* encoding                                    */
    vec_u32(&head, 0);  /* termination                                 */
    vec_u32(&head, 1);  /* directions                                  */
    vec_u32(&head, (uint32_t)n);
    ptr_at = head.len;
    for (i = 0; i < n; i++) vec_u32(&head, 0); /* pointers, patched    */

    for (i = 0; i < n; i++) {
        uint32_t y;
        long count_at, rle_at;
        frame_at[i] = (long)data.len;
        vec_u32(&data, 0);            /* flipped: bottom-up storage      */
        vec_u32(&data, fr[i].w);
        vec_u32(&data, fr[i].h);
        vec_u32(&data, 0);            /* offset x                        */
        vec_u32(&data, 0);            /* offset y                        */
        vec_u32(&data, 0);            /* unknown                         */
        vec_u32(&data, 0);            /* next block                      */
        count_at = (long)data.len;
        vec_u32(&data, 0);            /* length, patched                 */
        rle_at = (long)data.len;
        for (y = fr[i].h; y-- > 0;)   /* bottom-up: last row written = 0 */
            rle_row(&data, fr[i].px + (size_t)y * fr[i].w, fr[i].w);
        {
            uint8_t b[4];
            uint32_t rle_len = (uint32_t)((long)data.len - rle_at);
            unsigned k;
            for (k = 0; k < 4; k++) b[k] = (uint8_t)(rle_len >> (8u * k));
            memcpy(data.buf + count_at, b, 4);
        }
        vec_put(&data, "\0\0\0", 3);  /* frame terminator                */
    }

    total = head.len + data.len;
    if (total <= cap) {
        for (i = 0; i < n; i++) {
            uint32_t p = (uint32_t)(head.len + frame_at[i]);
            unsigned k;
            for (k = 0; k < 4; k++)
                head.buf[ptr_at + i * 4 + k] = (uint8_t)(p >> (8u * k));
        }
        memcpy(out, head.buf, head.len);
        memcpy(out + head.len, data.buf, data.len);
    } else {
        total = 0;
    }
    free(head.buf);
    free(data.buf);
    free(frame_at);
    return total;
}

/* ------------------------------------------------------------------ *
 * Shared fixtures
 * ------------------------------------------------------------------ */

static const uint8_t px0[] = { 0x11, 0x12, 0x13, 0x14 };
static const uint8_t px1[] = { 0x21, 0x00, 0x23, 0x00, 0x25, 0x26 };
static const uint8_t px2[] = { 0x31, 0x32, 0x00, 0x34, 0x35, 0x00 };
static const t_frame frames[3] = { { 2, 2, px0 }, { 3, 2, px1 },
                                   { 2, 3, px2 } };

static const t_glyph glyphs[5] = {
    { 'A', 4, 2, 1, 1 },
    { 'B', 3, 3, 2, 1 },
    { 'W', 0, 2, 0, 1 }, /* zero advance (real fontexocet8 ships these) */
    { 'M', 1, 1, 0, 1 }, /* record 1x1 but frame 0 is 2x2: frame wins   */
    { 'X', 5, 2, 9, 0 }, /* present=0 AND frame OOR: miss either way    */
};

static uint8_t tblbuf[512];
static size_t  tblen;
static uint8_t dc6buf[4096];
static size_t  dc6len;

static void build_fixtures(void) {
    tblen = build_tbl(tblbuf, sizeof tblbuf, glyphs, 5);
    dc6len = build_dc6(dc6buf, sizeof dc6buf, frames, 3);
    CHECK(tblen == 12 + 5 * 14);
    CHECK(dc6len != 0);
}

static void mk_surface(d2r_surface *s, uint8_t *mem) {
    memset(mem, BG, SP * SH);
    s->w = SW;
    s->h = SH;
    s->pitch = SP;
    s->indices = mem;
}

/* Compare the visible w*h window row by row and require the pitch
 * padding (cols >= w) to be untouched background: blits must never
 * write above w. */
static void expect_window(const d2r_surface *s, const uint8_t exp[SH][SW]) {
    uint32_t x, y;
    for (y = 0; y < SH; y++) {
        for (x = 0; x < SW; x++) {
            uint8_t got = s->indices[y * s->pitch + x];
            if (got != exp[y][x]) {
                failed++;
                printf("FAIL %s:%d: pixel (%u,%u) got %02x want %02x\n",
                       __FILE__, __LINE__, x, y, got, exp[y][x]);
            } else {
                checks++;
            }
        }
        for (x = SW; x < s->pitch; x++)
            CHECK(s->indices[y * s->pitch + x] == BG);
    }
}

static void open_fixtures(d2r_font_tbl *font, d2r_dc6 *sheet) {
    CHECK(d2r_font_tbl_open(font, tblbuf, tblen) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(sheet, dc6buf, dc6len) == D2R_DC6_OK);
    CHECK(sheet->frame_count == 3);
}

static const uint8_t blank[SH][SW] = {
    { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
    { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
    { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
    { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
    { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
    { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
};

/* ------------------------------------------------------------------ *
 * 1. exact render bytes for "AB" (hand-derived above)
 * ------------------------------------------------------------------ */

static void test_exact_ab(void) {
    static uint8_t mem[SP * SH];
    d2r_surface s;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    uint8_t scratch[64];
    d2r_font_raster_metrics mm;
    static const uint8_t exp[SH][SW] = {
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, 0x21, BG, 0x23, BG, 0x31, 0x32, BG, BG },
        { BG, BG, BG, 0x25, 0x26, BG, BG, 0x34, BG, BG },
        { BG, BG, BG, BG, BG, BG, 0x35, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
    };
    static const uint16_t ab[2] = { 'A', 'B' };

    open_fixtures(&font, &sheet);
    mk_surface(&s, mem);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    CHECK(d2r_font_raster_measure(&font, &sheet, ab, 2, &opts, &mm) ==
          D2R_FONT_RASTER_OK);
    CHECK(mm.width == 7 && mm.height == 3 && mm.cells == 2);
    CHECK(mm.misses == 0 && mm.scratch_bytes == 6);

    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, ab, 2, 2, 1,
                               &opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 7 && mm.height == 3 && mm.cells == 2);
    CHECK(mm.misses == 0 && mm.scratch_bytes == 6);
    expect_window(&s, exp);

    d2r_dc6_free(&sheet);
    puts("font_raster: exact \"AB\" bytes + metrics ok");
}

/* ------------------------------------------------------------------ *
 * 2. clipping at every edge
 * ------------------------------------------------------------------ */

static void test_clipping(void) {
    static uint8_t mem[SP * SH];
    d2r_surface s;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    uint8_t scratch[64];
    static const uint16_t ab[2] = { 'A', 'B' };
    static const uint16_t a[1] = { 'A' };
    static const uint16_t b[1] = { 'B' };
    int rc;

    open_fixtures(&font, &sheet);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    /* right edge: 'A' at pen 8 loses its last column, 'B' (pen 12) is
     * entirely outside; pad bytes stay background */
    {
        static const uint8_t exp[SH][SW] = {
            { BG, BG, BG, BG, BG, BG, BG, BG, 0x21, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, 0x25 },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
        };
        mk_surface(&s, mem);
        rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, ab, 2, 8, 0,
                                  &opts, NULL);
        CHECK(rc == D2R_FONT_RASTER_OK);
        expect_window(&s, exp);
    }

    /* left edge: x = -1 clips 'A's first column, 'B' lands at pen 3 */
    {
        static const uint8_t exp[SH][SW] = {
            { BG, 0x23, BG, 0x31, 0x32, BG, BG, BG, BG, BG },
            { 0x25, 0x26, BG, BG, 0x34, BG, BG, BG, BG, BG },
            { BG, BG, BG, 0x35, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
        };
        mk_surface(&s, mem);
        rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, ab, 2, -1, 0,
                                  &opts, NULL);
        CHECK(rc == D2R_FONT_RASTER_OK);
        expect_window(&s, exp);
    }

    /* bottom edge: y = 4 leaves one row for 'A', clips 'B's last row */
    {
        static const uint8_t exp[SH][SW] = {
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, 0x21, BG, 0x23, BG, 0x31, 0x32, BG, BG },
            { BG, BG, BG, 0x25, 0x26, BG, BG, 0x34, BG, BG }
        };
        mk_surface(&s, mem);
        rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, ab, 2, 2, 4,
                                  &opts, NULL);
        CHECK(rc == D2R_FONT_RASTER_OK);
        expect_window(&s, exp);
    }

    /* top edge: 'B' at y = -2 shows only its bottom row (35 .) */
    {
        static const uint8_t exp[SH][SW] = {
            { BG, BG, BG, BG, BG, BG, 0x35, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
            { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
        };
        mk_surface(&s, mem);
        rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, b, 1, 6, -2,
                                  &opts, NULL);
        CHECK(rc == D2R_FONT_RASTER_OK);
        expect_window(&s, exp);
    }

    /* fully outside on all four sides: OK, nothing drawn */
    {
        mk_surface(&s, mem);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, SW, 0,
                                   &opts, NULL) == D2R_FONT_RASTER_OK);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0,
                                   (int32_t)SH, &opts,
                                   NULL) == D2R_FONT_RASTER_OK);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, b, 1, -4, 0,
                                   &opts, NULL) == D2R_FONT_RASTER_OK);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, b, 1, 0, -3,
                                   &opts, NULL) == D2R_FONT_RASTER_OK);
        expect_window(&s, blank);
    }

    d2r_dc6_free(&sheet);
    puts("font_raster: clipping at every edge ok");
}

/* ------------------------------------------------------------------ *
 * 3. transparency preserved
 * ------------------------------------------------------------------ */

static void test_transparency(void) {
    static uint8_t mem[SP * SH];
    d2r_surface s;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    d2r_font_raster_opts opaque_opts;
    uint8_t scratch[64];
    static const uint16_t a[1] = { 'A' };
    int rc;

    open_fixtures(&font, &sheet);
    mk_surface(&s, mem);
    memset(mem, 0x55, SP * SH);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0, 0, &opts,
                              NULL);
    CHECK(rc == D2R_FONT_RASTER_OK);
    /* frame 1 = 21 00 23 / 00 25 26: both transparent cells must show
     * the 0x55 background, opaque cells overwrite it */
    CHECK(s.indices[0] == 0x21 && s.indices[1] == 0x55 &&
          s.indices[2] == 0x23);
    CHECK(s.indices[s.pitch + 0] == 0x55 && s.indices[s.pitch + 1] == 0x25 &&
          s.indices[s.pitch + 2] == 0x26);

    /* transparency disabled must PUNCH the raw 0 index through */
    d2r_font_raster_opts_init(&opaque_opts, scratch, sizeof scratch);
    opaque_opts.transparent = 0;
    memset(mem, 0x55, SP * SH);
    rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0, 0,
                              &opaque_opts, NULL);
    CHECK(rc == D2R_FONT_RASTER_OK);
    CHECK(s.indices[1] == 0x00 && s.indices[s.pitch] == 0x00);

    d2r_dc6_free(&sheet);
    puts("font_raster: transparency preserved ok");
}

/* ------------------------------------------------------------------ *
 * 4. color remap correctness
 * ------------------------------------------------------------------ */

static void test_remap(void) {
    static uint8_t mem[SP * SH];
    static uint8_t remap[256];
    d2r_surface s;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    uint8_t scratch[64];
    static const uint16_t a[1] = { 'A' };
    unsigned i;
    int rc;

    open_fixtures(&font, &sheet);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    /* shift_remap vectors + D2-style palette-shift rendering */
    CHECK(d2r_font_raster_shift_remap(remap, 0x80) == D2R_FONT_RASTER_OK);
    CHECK(remap[0] == 0x80 && remap[1] == 0x81 && remap[255] == 0x7f);
    CHECK(d2r_font_raster_shift_remap(NULL, 1) == D2R_FONT_RASTER_ERR_ARG);
    mk_surface(&s, mem);
    opts.remap = remap;
    rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0, 0, &opts,
                              NULL);
    CHECK(rc == D2R_FONT_RASTER_OK);
    CHECK(s.indices[0] == 0x21 + 0x80 && s.indices[2] == 0x23 + 0x80);
    CHECK(s.indices[s.pitch + 1] == 0x25 + 0x80 &&
          s.indices[s.pitch + 2] == 0x26 + 0x80);
    /* transparency is tested on the ORIGINAL index: the 0 cells must be
     * skipped, NOT written as remap[0] = 0x80 */
    CHECK(s.indices[1] == BG && s.indices[s.pitch] == BG);

    /* custom remap: one entry */
    for (i = 0; i < 256; i++) remap[i] = (uint8_t)i;
    remap[0x21] = 0xC7;
    opts.remap = remap;
    memset(mem, BG, SP * SH);
    rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0, 0, &opts,
                              NULL);
    CHECK(rc == D2R_FONT_RASTER_OK);
    CHECK(s.indices[0] == 0xC7 && s.indices[2] == 0x23);

    /* an opaque value remapped ONTO the transparent index is still
     * WRITTEN (documented raster semantics: transparency precedes
     * translation), while genuinely transparent cells stay skipped */
    for (i = 0; i < 256; i++) remap[i] = (uint8_t)i;
    remap[0x25] = 0x00;
    opts.remap = remap;
    memset(mem, BG, SP * SH);
    rc = d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0, 0, &opts,
                              NULL);
    CHECK(rc == D2R_FONT_RASTER_OK);
    CHECK(s.indices[s.pitch + 1] == 0x00);
    CHECK(s.indices[1] == BG);

    opts.remap = NULL;
    d2r_dc6_free(&sheet);
    puts("font_raster: shift + custom remap ok");
}

/* ------------------------------------------------------------------ *
 * 5. measure vs render agreement
 * ------------------------------------------------------------------ */

/* Rightmost/bottommost non-background pixel extent (0 = nothing). */
static unsigned max_written_col(const d2r_surface *s) {
    uint32_t x, y;
    unsigned best = 0;
    int any = 0;
    for (y = 0; y < s->h; y++)
        for (x = 0; x < s->w; x++)
            if (s->indices[y * s->pitch + x] != BG) {
                any = 1;
                if (x >= best) best = x + 1;
            }
    return any ? best : 0;
}

static unsigned max_written_row(const d2r_surface *s) {
    uint32_t x, y;
    unsigned best = 0;
    int any = 0;
    for (y = 0; y < s->h; y++)
        for (x = 0; x < s->w; x++)
            if (s->indices[y * s->pitch + x] != BG) {
                any = 1;
                if (y >= best) best = y + 1;
            }
    return any ? best : 0;
}

static void test_measure_agreement(void) {
    static uint8_t mem[SP * SH];
    d2r_surface s;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    d2r_font_raster_opts stop_opts;
    static uint8_t scratch[256];
    d2r_font_raster_metrics mm;
    unsigned i;
    static const struct {
        uint16_t codes[3];
        size_t n;
        long width, height, cells, misses;
        unsigned maxcol, maxrow; /* rendered at (0,0), unclipped */
    } cases[] = {
        { { 'A', 'B', 0 }, 2, 7, 3, 2, 0, 6, 3 },
        { { 'A', 0, 0 },   1, 4, 2, 1, 0, 3, 2 },
        { { 'B', 'A', 0 }, 2, 7, 3, 2, 0, 6, 3 },
        { { 'A', 'W', 0 }, 2, 4, 2, 2, 0, 6, 2 },
        { { 'W', 'A', 0 }, 2, 4, 2, 2, 0, 3, 2 },
        { { 'X', 'A', 0 }, 2, 4, 2, 1, 1, 3, 2 },
        { { 'A', 'X', 0 }, 2, 4, 2, 1, 1, 3, 2 },
        { { 'M', 'X', 0 }, 2, 1, 2, 1, 1, 2, 2 },
        { { 'A', 'B', 'X' }, 3, 7, 3, 2, 1, 6, 3 }
    };

    open_fixtures(&font, &sheet);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);
    d2r_font_raster_opts_init(&stop_opts, scratch, sizeof scratch);
    stop_opts.miss_policy = D2R_FONT_RASTER_MISS_STOP;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        d2r_font_raster_metrics tm;
        mk_surface(&s, mem);
        CHECK(d2r_font_raster_measure(&font, &sheet, cases[i].codes,
                                      cases[i].n, &opts,
                                      &mm) == D2R_FONT_RASTER_OK);
        CHECK(mm.width == cases[i].width);
        CHECK(mm.height == cases[i].height);
        CHECK(mm.cells == cases[i].cells);
        CHECK(mm.misses == cases[i].misses);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet,
                                   cases[i].codes, cases[i].n, 0, 0, &opts,
                                   &tm) == D2R_FONT_RASTER_OK);
        /* text's own metrics must agree with measure() exactly */
        CHECK(tm.width == mm.width && tm.height == mm.height);
        CHECK(tm.cells == mm.cells && tm.misses == mm.misses);
        CHECK(tm.scratch_bytes == mm.scratch_bytes);
        /* and the pixels must agree with the metrics */
        CHECK(max_written_col(&s) == cases[i].maxcol);
        CHECK(max_written_row(&s) == cases[i].maxrow);
    }

    /* STOP policy: everything after (and including) the first miss is
     * gone */
    {
        static const uint16_t xab[3] = { 'X', 'A', 'B' };
        static const uint16_t abx[3] = { 'A', 'B', 'X' };
        mk_surface(&s, mem);
        CHECK(d2r_font_raster_measure(&font, &sheet, xab, 3, &stop_opts,
                                      &mm) == D2R_FONT_RASTER_OK);
        CHECK(mm.width == 0 && mm.cells == 0 && mm.misses == 1);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, xab, 3, 0, 0,
                                   &stop_opts,
                                   NULL) == D2R_FONT_RASTER_OK);
        CHECK(max_written_col(&s) == 0 && max_written_row(&s) == 0);
        CHECK(d2r_font_raster_measure(&font, &sheet, abx, 3, &stop_opts,
                                      &mm) == D2R_FONT_RASTER_OK);
        CHECK(mm.width == 7 && mm.cells == 2 && mm.misses == 1);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, abx, 3, 0, 0,
                                   &stop_opts, &mm) == D2R_FONT_RASTER_OK);
        CHECK(mm.width == 7 && mm.misses == 1);
        CHECK(max_written_col(&s) == 6); /* identical to plain "AB" */
    }

    d2r_dc6_free(&sheet);
    puts("font_raster: measure/render agreement ok");
}

/* ------------------------------------------------------------------ *
 * 6. empty string + ascii wrapper
 * ------------------------------------------------------------------ */

static void test_empty_and_ascii(void) {
    static uint8_t mem[SP * SH], mem2[SP * SH];
    d2r_surface s, s2;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    d2r_font_raster_opts stop_opts;
    uint8_t scratch[64];
    d2r_font_raster_metrics mm;
    static const uint16_t none[1] = { 0 };
    static const uint16_t ab[2] = { 'A', 'B' };

    open_fixtures(&font, &sheet);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    /* empty: NULL codes with n == 0, non-NULL codes with n == 0; both
     * OK, both leave the surface untouched, zero metrics */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, NULL, 0, 3, 3,
                               &opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 0 && mm.height == 0 && mm.cells == 0 &&
          mm.misses == 0 && mm.scratch_bytes == 0);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, none, 0, 3, 3,
                               &opts, NULL) == D2R_FONT_RASTER_OK);
    expect_window(&s, blank);
    CHECK(d2r_font_raster_measure(&font, &sheet, NULL, 0, &opts,
                                  &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 0 && mm.height == 0);

    /* ascii wrapper: NULL/empty accepted, bytes widen to codepoints */
    CHECK(d2r_font_raster_text_ascii(&s, SP * SH, &font, &sheet, "", 0, 0,
                                     &opts) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text_ascii(&s, SP * SH, &font, &sheet, NULL, 0, 0,
                                     &opts) == D2R_FONT_RASTER_ERR_ARG);
    mk_surface(&s, mem);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text_ascii(&s, SP * SH, &font, &sheet, "AB", 2, 1,
                                     &opts) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &font, &sheet, ab, 2, 2, 1,
                               &opts, NULL) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem, mem2, SP * SH) == 0);

    /* ascii STOP at the first byte with no glyph record ('~' = 0x7E) */
    d2r_font_raster_opts_init(&stop_opts, scratch, sizeof scratch);
    stop_opts.miss_policy = D2R_FONT_RASTER_MISS_STOP;
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text_ascii(&s, SP * SH, &font, &sheet, "AB~BA", 0,
                                     0, &stop_opts) == D2R_FONT_RASTER_OK);
    /* only "AB" (at 0,0) may be on the surface */
    CHECK(max_written_col(&s) == 6 && max_written_row(&s) == 3);

    d2r_dc6_free(&sheet);
    puts("font_raster: empty string + ascii wrapper ok");
}

/* ------------------------------------------------------------------ *
 * 7. robustness: dim mismatch, scratch bound, surfaces, args, errstr
 * ------------------------------------------------------------------ */

static void test_robustness(void) {
    static uint8_t mem[SP * SH];
    d2r_surface s;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    d2r_font_raster_opts tiny;
    uint8_t scratch[64];
    d2r_font_raster_metrics mm;
    static const uint16_t m[1] = { 'M' }; /* record 1x1, frame 2x2 */
    static const uint16_t a[1] = { 'A' };
    static const uint8_t exp_m[SH][SW] = {
        { 0x11, 0x12, BG, BG, BG, BG, BG, BG, BG, BG },
        { 0x13, 0x14, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
    };

    open_fixtures(&font, &sheet);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    /* the frame is the truth: 'M' (record 1x1) draws the whole 2x2
     * frame 0 and advances 1 */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, m, 1, 0, 0,
                               &opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 1 && mm.height == 2 && mm.scratch_bytes == 4);
    expect_window(&s, exp_m);

    /* scratch one byte short of the frame: ERR_SCRATCH, untouched */
    d2r_font_raster_opts_init(&tiny, scratch, 3);
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, m, 1, 0, 0,
                               &tiny, NULL) == D2R_FONT_RASTER_ERR_SCRATCH);
    expect_window(&s, blank);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0, 0,
                               &tiny,
                               NULL) == D2R_FONT_RASTER_ERR_SCRATCH); /* 6 */

    /* NULL opts = defaults with scratch NULL/0: empty OK, glyph fails */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, NULL, 0, 0, 0,
                               NULL, NULL) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, a, 1, 0, 0, NULL,
                               NULL) == D2R_FONT_RASTER_ERR_SCRATCH);
    expect_window(&s, blank);

    /* surface validation failures map to ERR_BOUNDS */
    {
        d2r_surface bad = s;
        bad.pitch = SW - 1; /* pitch < w */
        CHECK(d2r_font_raster_text(&bad, SP * SH, &font, &sheet, a, 1, 0, 0,
                                   &opts,
                                   NULL) == D2R_FONT_RASTER_ERR_BOUNDS);
        /* span = (SH-1)*SP + SW = 70; anything below must be BOUNDS
         * (final-row padding need not be present, so -1 would pass) */
        CHECK(d2r_font_raster_text(&s, (size_t)(SH - 1) * SP, &font, &sheet,
                                   a, 1, 0, 0, &opts,
                                   NULL) == D2R_FONT_RASTER_ERR_BOUNDS);
    }

    /* argument errors */
    CHECK(d2r_font_raster_text(NULL, SP * SH, &font, &sheet, a, 1, 0, 0,
                               &opts, NULL) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_text(&s, SP * SH, NULL, &sheet, a, 1, 0, 0, &opts,
                               NULL) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, NULL, a, 1, 0, 0, &opts,
                               NULL) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, NULL, 1, 0, 0,
                               &opts, NULL) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_text_ascii(&s, SP * SH, &font, &sheet, NULL, 0, 0,
                                     &opts) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_measure(NULL, &sheet, a, 1, &opts,
                                  &mm) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_measure(&font, NULL, a, 1, &opts,
                                  &mm) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_measure(&font, &sheet, NULL, 1, &opts,
                                  &mm) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_measure(&font, &sheet, a, 1, &opts,
                                  NULL) == D2R_FONT_RASTER_ERR_ARG);
    CHECK(d2r_font_raster_measure(&font, &sheet, a, 1, &opts,
                                  &mm) == D2R_FONT_RASTER_OK);

    /* error strings stay stable */
    CHECK(strcmp(d2r_font_raster_errstr(D2R_FONT_RASTER_OK), "ok") == 0);
    CHECK(strcmp(d2r_font_raster_errstr(D2R_FONT_RASTER_ERR_ARG),
                 "bad argument") == 0);
    CHECK(strcmp(d2r_font_raster_errstr(999), "unknown error") == 0);

    d2r_dc6_free(&sheet);
    puts("font_raster: robustness (mismatch/scratch/surface/args) ok");
}

/* ------------------------------------------------------------------ *
 * 8. determinism: double render identical, re-render idempotent
 * ------------------------------------------------------------------ */

static void test_determinism(void) {
    static uint8_t mem1[SP * SH], mem2[SP * SH];
    d2r_surface s1, s2;
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_font_raster_opts opts;
    uint8_t scratch[64];
    static const uint16_t awb[3] = { 'A', 'W', 'B' };

    open_fixtures(&font, &sheet);
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    mk_surface(&s1, mem1);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s1, SP * SH, &font, &sheet, awb, 3, 1, 1,
                               &opts, NULL) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &font, &sheet, awb, 3, 1, 1,
                               &opts, NULL) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem1, mem2, SP * SH) == 0);

    /* rendering the same string again over the result must be a fixed
     * point (opaque pixels overwrite identically, transparent skip) */
    CHECK(d2r_font_raster_text(&s1, SP * SH, &font, &sheet, awb, 3, 1, 1,
                               &opts, NULL) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem1, mem2, SP * SH) == 0);

    d2r_dc6_free(&sheet);
    puts("font_raster: determinism (double render + idempotence) ok");
}

/* ------------------------------------------------------------------ *
 * 9. fuzz-lite: truncated/garbled table and sheet never crash
 * ------------------------------------------------------------------ */

static void test_fuzz(void) {
    static uint8_t mem[SP * SH];
    static uint8_t tb[512], db[4096];
    d2r_surface s;
    d2r_font_tbl fgood, font;
    d2r_dc6 sgood, sheet;
    d2r_font_raster_opts opts;
    static uint8_t scratch[256];
    d2r_font_raster_metrics mm;
    static const uint16_t ab[2] = { 'A', 'B' };
    size_t cut, i;
    int rc;

    open_fixtures(&fgood, &sgood); /* the healthy pair for compositions */
    mk_surface(&s, mem);           /* content irrelevant here          */
    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);

    /* font table: truncation at EVERY byte. Unaligned/short cuts die on
     * open; aligned cuts are legitimate shorter tables whose glyphs
     * still render (or miss) without touching memory past the buffer. */
    for (cut = 0; cut < tblen; cut++) {
        memcpy(tb, tblbuf, cut);
        rc = d2r_font_tbl_open(&font, tb, cut);
        if (cut < 12 || (cut - 12) % 14 != 0) {
            CHECK(rc == D2R_FONT_TBL_ERR_TRUNCATED);
            continue;
        }
        CHECK(rc == D2R_FONT_TBL_OK);
        rc = d2r_font_raster_text(&s, SP * SH, &font, &sgood, ab, 2, 0, 0,
                                  &opts, &mm);
        CHECK(rc == D2R_FONT_RASTER_OK);
        CHECK(d2r_font_raster_measure(&font, &sgood, ab, 2, &opts,
                                      &mm) == D2R_FONT_RASTER_OK);
    }

    /* sheet: truncation at EVERY byte. Parse rejects almost everything
     * (pointers/headers are bounds-checked); anything that still parses
     * must render OK or fail with the frame error — never crash. */
    for (cut = 0; cut < dc6len; cut++) {
        memcpy(db, dc6buf, cut);
        rc = d2r_dc6_parse(&sheet, db, cut);
        if (rc != D2R_DC6_OK) continue;
        rc = d2r_font_raster_text(&s, SP * SH, &fgood, &sheet, ab, 2, 0, 0,
                                  &opts, &mm);
        CHECK(rc == D2R_FONT_RASTER_OK || rc == D2R_FONT_RASTER_ERR_FRAME);
        d2r_dc6_free(&sheet);
    }

    /* garble sweeps: flipping any byte of either fixture must end in a
     * defined outcome (BAD_MAGIC / TRUNCATED / parse error / miss / OK) */
    for (i = 0; i < tblen; i++) {
        memcpy(tb, tblbuf, tblen);
        tb[i] = (uint8_t)(tb[i] ^ 0xFF);
        rc = d2r_font_tbl_open(&font, tb, tblen);
        CHECK(rc == D2R_FONT_TBL_OK || rc == D2R_FONT_TBL_ERR_BAD_MAGIC ||
              rc == D2R_FONT_TBL_ERR_TRUNCATED);
        if (rc == D2R_FONT_TBL_OK) {
            rc = d2r_font_raster_text(&s, SP * SH, &font, &sgood, ab, 2, 0,
                                      0, &opts, &mm);
            CHECK(rc == D2R_FONT_RASTER_OK ||
                  rc == D2R_FONT_RASTER_ERR_FRAME ||
                  rc == D2R_FONT_RASTER_ERR_SCRATCH);
        }
    }
    for (i = 0; i < dc6len; i++) {
        memcpy(db, dc6buf, dc6len);
        db[i] = (uint8_t)(db[i] ^ 0xFF);
        rc = d2r_dc6_parse(&sheet, db, dc6len);
        if (rc != D2R_DC6_OK) continue;
        rc = d2r_font_raster_text(&s, SP * SH, &fgood, &sheet, ab, 2, 0, 0,
                                  &opts, &mm);
        CHECK(rc == D2R_FONT_RASTER_OK || rc == D2R_FONT_RASTER_ERR_FRAME ||
              rc == D2R_FONT_RASTER_ERR_SCRATCH);
        d2r_dc6_free(&sheet);
    }

    d2r_dc6_free(&sgood);
    puts("font_raster: fuzz-lite (truncation + garble) ok");
}

/* ------------------------------------------------------------------ *
 * 10. MISS_FALLBACK — the original game's miss semantics (oracle:
 *     RENDER_SWEEP_264, 96 fallback-compose rows): a miss draws font
 *     record 31 (code 0x1F in stock tables) with ITS advance width byte
 *     and CONTINUES; the game has no skip/stop policy (dst(skip) ==
 *     dst(stop) per (font, L)). Self-contained 32-record fixture.
 * ------------------------------------------------------------------ */

static void test_miss_fallback(void) {
    static uint8_t mem[SP * SH], mem2[SP * SH];
    static uint8_t tb[512];
    d2r_surface s, s2;
    d2r_font_tbl font, alt_font;
    d2r_dc6 sheet;
    d2r_font_raster_opts fb_opts, skip_opts, stop_opts;
    uint8_t scratch[64];
    d2r_font_raster_metrics mm, tm;
    t_glyph fb_glyphs[32];
    size_t tblen_fb;
    unsigned i;
    static const uint16_t x[1] = { 0x100 };      /* absent code = miss  */
    static const uint16_t xa[2] = { 0x100, 'A' };
    static const uint16_t xb[2] = { 0x100, 'B' };
    static const uint16_t ax[2] = { 'A', 0x100 };
    static const uint16_t axa[3] = { 'A', 0x100, 'A' };
    static const uint16_t a1f[2] = { 'A', 0x1F };
    static const uint16_t one_f[1] = { 0x1F };
    static const uint8_t exp_axa[SH][SW] = {
        { 0x21, BG, 0x23, BG, 0x11, 0x12, 0x21, BG, 0x23, BG },
        { BG, 0x25, 0x26, BG, 0x13, 0x14, BG, 0x25, 0x26, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
    };
    /* miss at pen 0 (record 31 = frame 0), 'B' at pen 2 (its width byte
     * 2 is the ONLY advance the fallback may contribute) */
    static const uint8_t exp_xb[SH][SW] = {
        { 0x11, 0x12, 0x31, 0x32, BG, BG, BG, BG, BG, BG },
        { 0x13, 0x14, BG, 0x34, BG, BG, BG, BG, BG, BG },
        { BG, BG, 0x35, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
    };
    /* fallback frame 3-wide clipped at the right edge: one column only */
    static const uint8_t exp_xclip[SH][SW] = {
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, 0x11 },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, 0x13 },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG },
        { BG, BG, BG, BG, BG, BG, BG, BG, BG, BG }
    };
    static const struct {
        uint16_t codes[4];
        size_t n;
        long width, height, cells, misses;
    } cases[] = {
        { { 0x100, 0 },            1, 2, 2, 1, 1 },
        { { 'A', 0x100, 0 },       2, 6, 2, 2, 1 },
        { { 0x100, 0x100, 0 },     2, 4, 2, 2, 2 },
        { { 0x100, 'B', 'A', 0 },  3, 9, 3, 3, 1 },
        { { 0x1F, 0 },             1, 2, 2, 1, 0 },
        { { 'A', 0x1F, 0 },        2, 6, 2, 2, 0 },
        { { 'A', 'B', 0x100, 0 },  3, 9, 3, 3, 1 }
    };

    /* records: 0='A' (adv 4, frame 1), 1='B' (adv 3, frame 2),
     * 2..30 filler (absent codes), 31 = code 0x1F, adv 2, frame 0. */
    fb_glyphs[0] = (t_glyph){ 'A', 4, 2, 1, 1 };
    fb_glyphs[1] = (t_glyph){ 'B', 3, 3, 2, 1 };
    for (i = 2; i < 31; i++)
        fb_glyphs[i] = (t_glyph){ (uint16_t)i, 0, 0, 0, 0 };
    fb_glyphs[31] = (t_glyph){ 0x1F, 2, 2, 0, 1 };
    tblen_fb = build_tbl(tb, sizeof tb, fb_glyphs, 32);
    CHECK(tblen_fb == 12 + 32 * 14);
    CHECK(d2r_font_tbl_open(&font, tb, tblen_fb) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&sheet, dc6buf, dc6len) == D2R_DC6_OK);

    d2r_font_raster_opts_init(&fb_opts, scratch, sizeof scratch);
    fb_opts.miss_policy = D2R_FONT_RASTER_MISS_FALLBACK;
    d2r_font_raster_opts_init(&skip_opts, scratch, sizeof scratch);
    d2r_font_raster_opts_init(&stop_opts, scratch, sizeof scratch);
    stop_opts.miss_policy = D2R_FONT_RASTER_MISS_STOP;

    /* per-glyph fallback + continue: miss draws record 31 at pen 4 and
     * the tail 'A' lands at pen 6 (4 + fallback advance 2) */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_measure(&font, &sheet, axa, 3, &fb_opts,
                                  &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 10 && mm.height == 2 && mm.cells == 3);
    CHECK(mm.misses == 1 && mm.scratch_bytes == 6);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, axa, 3, 0, 0,
                               &fb_opts, &tm) == D2R_FONT_RASTER_OK);
    CHECK(tm.width == mm.width && tm.height == mm.height);
    CHECK(tm.cells == mm.cells && tm.misses == mm.misses);
    CHECK(tm.scratch_bytes == mm.scratch_bytes);
    expect_window(&s, exp_axa);

    /* the fallback draw IS a normal 0x1F draw: FALLBACK[A, miss] ==
     * SKIP[A, 0x1F] byte-for-byte (advance, frame, everything) */
    mk_surface(&s, mem);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, ax, 2, 0, 0,
                               &fb_opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &font, &sheet, a1f, 2, 0, 0,
                               &skip_opts, &tm) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem, mem2, SP * SH) == 0);
    CHECK(mm.width == 6 && tm.width == 6 && mm.cells == 2);
    CHECK(mm.misses == 1 && tm.misses == 0);

    /* a miss draws record 31 whatever the missed code is */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, x, 1, 0, 0,
                               &fb_opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 2 && mm.misses == 1 && mm.cells == 1);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &font, &sheet, one_f, 1, 0, 0,
                               &skip_opts, &tm) == D2R_FONT_RASTER_OK);
    CHECK(tm.misses == 0);
    CHECK(memcmp(mem, mem2, SP * SH) == 0);

    /* advance width byte: 'B' after a miss sits at pen 2 == record 31's
     * width byte (not 0, not the missed code's anything) */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, xb, 2, 0, 0,
                               &fb_opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 5 && mm.height == 3 && mm.cells == 2);
    CHECK(mm.misses == 1);
    expect_window(&s, exp_xb);

    /* measure == render under FALLBACK over the case list */
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        mk_surface(&s, mem);
        CHECK(d2r_font_raster_measure(&font, &sheet, cases[i].codes,
                                      cases[i].n, &fb_opts,
                                      &mm) == D2R_FONT_RASTER_OK);
        CHECK(mm.width == cases[i].width);
        CHECK(mm.height == cases[i].height);
        CHECK(mm.cells == cases[i].cells);
        CHECK(mm.misses == cases[i].misses);
        CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet,
                                   cases[i].codes, cases[i].n, 0, 0,
                                   &fb_opts, &tm) == D2R_FONT_RASTER_OK);
        CHECK(tm.width == mm.width && tm.height == mm.height);
        CHECK(tm.cells == mm.cells && tm.misses == mm.misses);
    }

    /* fallback frames clip like any frame */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, x, 1, SW - 1, 0,
                               &fb_opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 2 && mm.misses == 1); /* advance survives clipping */
    expect_window(&s, exp_xclip);

    /* ascii wrapper falls back per byte ('01' is absent) */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text_ascii(&s, SP * SH, &font, &sheet, "A\01A", 0,
                                     0, &fb_opts) == D2R_FONT_RASTER_OK);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &font, &sheet, axa, 3, 0, 0,
                               &fb_opts, NULL) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem, mem2, SP * SH) == 0);

    /* the three policies are distinct renders of the same input */
    mk_surface(&s, mem);
    CHECK(d2r_font_raster_text(&s, SP * SH, &font, &sheet, xa, 2, 0, 0,
                               &fb_opts, NULL) == D2R_FONT_RASTER_OK);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &font, &sheet, xa, 2, 0, 0,
                               &skip_opts, NULL) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem, mem2, SP * SH) != 0);
    {
        static uint8_t mem3[SP * SH];
        d2r_surface s3;
        mk_surface(&s3, mem3);
        CHECK(d2r_font_raster_text(&s3, SP * SH, &font, &sheet, xa, 2, 0, 0,
                                   &stop_opts, NULL) == D2R_FONT_RASTER_OK);
        CHECK(memcmp(mem3, mem2, SP * SH) != 0); /* STOP: nothing drawn  */
        CHECK(memcmp(mem3, mem, SP * SH) != 0);
    }

    /* degrade: record 31 unresolvable -> that miss is SKIP-like
     * (draw nothing, advance 0, continue); dst == MISS_SKIP dst */
    fb_glyphs[31] = (t_glyph){ 0x1F, 2, 2, 0, 0 }; /* present = 0       */
    tblen_fb = build_tbl(tb, sizeof tb, fb_glyphs, 32);
    CHECK(d2r_font_tbl_open(&alt_font, tb, tblen_fb) == D2R_FONT_TBL_OK);
    mk_surface(&s, mem);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s, SP * SH, &alt_font, &sheet, xa, 2, 0, 0,
                               &fb_opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &alt_font, &sheet, xa, 2, 0, 0,
                               &skip_opts, &tm) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem, mem2, SP * SH) == 0);
    CHECK(mm.width == 4 && mm.cells == 1 && mm.misses == 1);
    CHECK(tm.width == mm.width && tm.cells == mm.cells);

    fb_glyphs[31] = (t_glyph){ 0x1F, 2, 2, 9, 1 }; /* frame OOR         */
    tblen_fb = build_tbl(tb, sizeof tb, fb_glyphs, 32);
    CHECK(d2r_font_tbl_open(&alt_font, tb, tblen_fb) == D2R_FONT_TBL_OK);
    mk_surface(&s, mem);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s, SP * SH, &alt_font, &sheet, xa, 2, 0, 0,
                               &fb_opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &alt_font, &sheet, xa, 2, 0, 0,
                               &skip_opts, &tm) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem, mem2, SP * SH) == 0);
    CHECK(mm.misses == 1 && mm.width == 4);

    /* record 31 absent entirely: table shorter than 32 records */
    tblen_fb = build_tbl(tb, sizeof tb, fb_glyphs, 2);
    CHECK(d2r_font_tbl_open(&alt_font, tb, tblen_fb) == D2R_FONT_TBL_OK);
    mk_surface(&s, mem);
    mk_surface(&s2, mem2);
    CHECK(d2r_font_raster_text(&s, SP * SH, &alt_font, &sheet, xa, 2, 0, 0,
                               &fb_opts, &mm) == D2R_FONT_RASTER_OK);
    CHECK(d2r_font_raster_text(&s2, SP * SH, &alt_font, &sheet, xa, 2, 0, 0,
                               &skip_opts, &tm) == D2R_FONT_RASTER_OK);
    CHECK(memcmp(mem, mem2, SP * SH) == 0);
    CHECK(mm.width == 4 && mm.misses == 1);
    CHECK(d2r_font_raster_measure(&alt_font, &sheet, xa, 2, &fb_opts,
                                  &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.width == 4 && mm.misses == 1 && mm.cells == 1);

    d2r_dc6_free(&sheet);
    puts("font_raster: MISS_FALLBACK (game miss semantics) ok");
}

/* ------------------------------------------------------------------ *
 * main
 * ------------------------------------------------------------------ */

int main(void) {
    build_fixtures();
    if (dc6len == 0 || tblen == 0) {
        printf("runtime font_raster: FAIL (fixture build)\n");
        return 1;
    }
    test_exact_ab();
    test_clipping();
    test_transparency();
    test_remap();
    test_measure_agreement();
    test_empty_and_ascii();
    test_robustness();
    test_determinism();
    test_fuzz();
    test_miss_fallback();
    if (failed != 0) {
        printf("runtime font_raster: FAIL (%u of %u checks failed)\n",
               failed, failed + checks);
        return 1;
    }
    printf("runtime font_raster: PASS (%u checks)\n", checks);
    return 0;
}
