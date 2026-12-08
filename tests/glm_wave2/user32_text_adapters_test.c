/* d2r/user32_text_adapters_test.c — authored-fixture tests for the
 * USER32-shaped text adapters.
 *
 * Fixtures are BUILT in-test (font .tbl writer, DC6 sheet writer, string
 * .tbl writer — all bit-exact per docs/research/formats.md); no Blizzard
 * bytes. Pixel expectations are HAND-DERIVED from the fixture tables:
 *
 *   sheet frames (row-major, 0x00 = transparent):
 *     frame 0 (2x2): 61 62 / 63 64
 *     frame 1 (3x2): 41 00 43 / 00 45 46          <- 'A'
 *     frame 2 (2x3): 51 52 / 00 54 / 55 00        <- 'B'
 *   font records:  code  adv  h  present  frame
 *     'A' 0x41 adv 4  1  1   'B' 0x42 adv 3  3  1
 *     'W' 0x57 adv 0  2  1   'X' 0x58 adv 5  2  0 (present=0 + frame OOR)
 *   header height byte 3 -> DrawTextA line advance 3 (ctx default).
 *   string TBL: "MenuStart" -> "AB", "Blank" -> "".
 *
 *   render "AB" at (2,1) on a 10x6 surface (pitch 12, bg 0x77):
 *     row0:  .  .  .  .  .  .  .  .  .  .
 *     row1:  .  . 41  . 43  . 51 52  .  .
 *     row2:  .  .  . 45 46  .  . 54  .  .
 *     row3:  .  .  .  .  .  . 55  .  .  .
 *   (advance sum is 7 but the ink box is cols 2..7 = 6 wide: the 'A'
 *   advance covers a trailing transparent column — hand-checked.)
 *
 * Coverage: exact render bytes; measure/render agreement; zero-advance
 * overdraw; unknown-glyph SKIP; surface-edge clipping (negative x/y,
 * right/bottom, fully outside); pitch padding untouched; TBL key draw ==
 * raw draw, key miss, no-table; remap with transparency; attach table
 * (replace, slots, reset, invalid ctx); guest-shaped TextOutA /
 * GetTextExtentPoint32A / ExtTextOutA(ETO_CLIPPED) / DrawTextA (plain,
 * CALCRECT, SINGLELINE alignment, multiline, NOCLIP, empty string);
 * DrawTextA no-context fallback equals the user32shim stub answer;
 * scratch-short ERR path leaves the surface untouched; shim-fn adapters
 * invoked through the published table with a stack d2r_cpu; registrar
 * row shape; determinism. Guest memory is a real d2r arena.
 */
#include "d2r/user32_text_adapters.h"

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

#define BG 0x77u
#define SW 10u
#define SH 6u
#define SP 12u
#define HDC1 0x00020000u /* user32shim DC-handle space */
#define HDC2 0x00020004u /* never attached (fallback)  */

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

static size_t build_ftbl(uint8_t *b, size_t cap, const t_glyph *gl,
                         size_t n) {
    size_t i;
    if (12u + n * 14u > cap) return 0;
    b[0] = 'W'; b[1] = 'o'; b[2] = 'o'; b[3] = '!'; b[4] = 0x01;
    tw_u16(b, 4, 1);              /* version                            */
    b[6] = 0; b[7] = 0; b[8] = 0; b[9] = 1; /* locale                   */
    b[10] = 3;                    /* header height = line advance       */
    b[11] = 20;                   /* header width (informational)       */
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

typedef struct { uint32_t w, h; const uint8_t *px; } t_frame;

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
        for (y = fr[i].h; y-- > 0;) rle_row(&data, fr[i].px + y * fr[i].w,
                                            fr[i].w);
        {
            uint8_t b[4];
            uint32_t rle_len = (uint32_t)((long)data.len - rle_at);
            unsigned k;
            for (k = 0; k < 4; k++) b[k] = (uint8_t)(rle_len >> (8u * k));
            memcpy(data.buf + count_at, b, 4);
        }
        vec_put(&data, "\0\0\0", 3); /* frame terminator                 */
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
 * Fixture writer: string .tbl (21-byte header + Indices + nodes + blob)
 * ------------------------------------------------------------------ */

typedef struct { const char *key, *value; } kv;

static void tw_u32(uint8_t *b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)((v >> 8) & 0xff);
    b[off + 2] = (uint8_t)((v >> 16) & 0xff);
    b[off + 3] = (uint8_t)((v >> 24) & 0xff);
}

static size_t build_stbl(uint8_t *b, size_t cap, const kv *items,
                         size_t n, uint32_t hash_size,
                         uint32_t max_tries) {
    size_t base, cur, i;
    uint32_t slots[8];

    if (n > 8 || n > hash_size) return 0;
    base = D2R_TBL_HEADER_SIZE + n * 2u + hash_size * D2R_TBL_NODE_SIZE;
    cur = base;

    for (i = 0; i < n; i++) {
        uint32_t h = d2r_tbl_hash_name(items[i].key);
        uint32_t t, slot = hash_size;
        for (t = 0; t < max_tries; t++) {
            uint32_t cand = (h % hash_size + t) % hash_size;
            size_t j;
            int used = 0;
            for (j = 0; j < i; j++)
                if (slots[j] == cand) used = 1;
            if (!used) { slot = cand; break; }
        }
        if (slot == hash_size) return 0;
        slots[i] = slot;
    }

    memset(b, 0, base);
    tw_u16(b, 0, 0x1234);                 /* CRC (opaque metadata)      */
    tw_u16(b, 2, (uint16_t)n);            /* NodesNumber                */
    tw_u32(b, 4, hash_size);
    b[8] = 1;                             /* version                    */
    tw_u32(b, 9, (uint32_t)base);         /* DataStartOffset            */
    tw_u32(b, 13, max_tries);

    for (i = 0; i < n; i++) {
        size_t klen = strlen(items[i].key) + 1;
        size_t vlen = strlen(items[i].value) + 1;
        size_t koff = cur, voff = cur + klen;
        uint8_t *node;
        if (cur + klen + vlen > cap) return 0;
        memcpy(b + koff, items[i].key, klen);
        memcpy(b + voff, items[i].value, vlen);
        cur += klen + vlen;

        tw_u16(b, D2R_TBL_HEADER_SIZE + i * 2u, (uint16_t)slots[i]);
        node = b + D2R_TBL_HEADER_SIZE + n * 2u +
               (size_t)slots[i] * D2R_TBL_NODE_SIZE;
        node[0] = 1;                      /* Active                     */
        tw_u16(node, 1, (uint16_t)i);     /* Index = record number      */
        tw_u32(node, 3, d2r_tbl_hash_name(items[i].key));
        tw_u32(node, 7, (uint32_t)koff);
        tw_u32(node, 11, (uint32_t)voff);
        tw_u16(node, 15, (uint16_t)vlen); /* includes the NUL           */
    }
    tw_u32(b, 17, (uint32_t)cur);         /* FileSize                   */
    return cur;
}

/* ------------------------------------------------------------------ *
 * Shared fixtures + surface helpers
 * ------------------------------------------------------------------ */

static const uint8_t px0[] = { 0x61, 0x62, 0x63, 0x64 };
static const uint8_t px1[] = { 0x41, 0x00, 0x43, 0x00, 0x45, 0x46 };
static const uint8_t px2[] = { 0x51, 0x52, 0x00, 0x54, 0x55, 0x00 };
static const t_frame frames[3] = { { 2, 2, px0 }, { 3, 2, px1 },
                                   { 2, 3, px2 } };

static const t_glyph glyphs[4] = {
    { 'A', 4, 2, 1, 1 },
    { 'B', 3, 3, 2, 1 },
    { 'W', 0, 2, 0, 1 }, /* zero advance */
    { 'X', 5, 2, 9, 0 }, /* present=0 AND frame OOR -> miss              */
};

static const kv strings[2] = {
    { "MenuStart", "AB" },
    { "Blank", "" },
};

static uint8_t  ftbuf[512], dc6buf[4096], stbuf[512];
static size_t   ftlen, dc6len, stlen;
static d2r_font_tbl font;
static d2r_dc6      sheet;
static d2r_tbl      tbl;

static uint8_t   surfmem[SP * SH + 64]; /* slack: no draw can overrun  */
static d2r_surface surf;
static uint8_t   scratch[256];

static d2r_user32_text_ctx g_ctx; /* the context attached under HDC1   */

static void fill_bg(void) { memset(surfmem, (int)BG, sizeof surfmem); }

static void build_fixtures(void) {
    fill_bg();
    d2r_surface_init(&surf, SW, SH, SP, surfmem);
    ftlen = build_ftbl(ftbuf, sizeof ftbuf, glyphs, 4);
    dc6len = build_dc6(dc6buf, sizeof dc6buf, frames, 3);
    stlen = build_stbl(stbuf, sizeof stbuf, strings, 2, 4, 8);
    CHECK(ftlen == 12 + 4 * 14);
    CHECK(dc6len != 0);
    CHECK(stlen != 0);
    CHECK(d2r_font_tbl_open(&font, ftbuf, ftlen) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&sheet, dc6buf, dc6len) == D2R_DC6_OK);
    CHECK(d2r_tbl_open(&tbl, stbuf, stlen) == D2R_TBL_OK);
}

static void attach_default(void) {
    d2r_user32_text_ctx_init(&g_ctx, &font, &sheet, &surf,
                             sizeof surfmem, scratch, sizeof scratch);
    g_ctx.strings = &tbl;
    CHECK(d2r_user32_text_attach(HDC1, &g_ctx) == D2R_USER32_TEXT_OK);
}

/* Compare the full visible window; the pitch padding (cols >= w) must
 * stay background: draws must never write above w. Expectation rows use
 * 0 for "background" (transparency is always honored in these fixtures,
 * so no expectation ever needs a literal 0x00 pixel). */
static void expect_screen(const uint8_t want[SH][SW]) {
    for (uint32_t y = 0; y < SH; y++) {
        for (uint32_t x = 0; x < SW; x++) {
            uint8_t w = want[y][x] ? want[y][x] : (uint8_t)BG;
            CHECK(surfmem[y * SP + x] == w);
        }
        for (uint32_t x = SW; x < SP; x++)
            CHECK(surfmem[y * SP + x] == BG);
    }
}

static const uint8_t all_bg[SH][SW] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
};

static void expect_bg_all(void) { expect_screen(all_bg); }

/* "AB" drawn at (2,1) — the comment-block expectation. */
static void expect_ab_at_2_1(void) {
    static const uint8_t want[SH][SW] = {
        { 0,    0,    0,    0,    0,    0,    0,    0,    0, 0 },
        { 0,    0,    0x41, 0,    0x43, 0,    0x51, 0x52, 0, 0 },
        { 0,    0,    0,    0x45, 0x46, 0,    0,    0x54, 0, 0 },
        { 0,    0,    0,    0,    0,    0,    0x55, 0,    0, 0 },
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    };
    expect_screen(want);
}

/* ------------------------------------------------------------------ *
 * Native core: draw, measure, key lookup, clipping, remap
 * ------------------------------------------------------------------ */

static void test_native(void) {
    d2r_font_raster_metrics m;

    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 2, 1, "AB", 2, &m) ==
          D2R_USER32_TEXT_OK);
    CHECK(m.width == 7 && m.height == 3 && m.cells == 2 && m.misses == 0);
    CHECK(m.scratch_bytes == 6); /* max frame w*h over cells            */
    expect_ab_at_2_1();

    /* measure/render agreement: extent == render metrics exactly. */
    int32_t cx = -1, cy = -1;
    CHECK(d2r_user32_text_extent(&g_ctx, "AB", 2, &cx, &cy) ==
          D2R_USER32_TEXT_OK);
    CHECK(cx == 7 && cy == 3);

    /* NULL metrics_out is allowed and changes nothing. */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 2, 1, "AB", 2, NULL) ==
          D2R_USER32_TEXT_OK);
    expect_ab_at_2_1();

    /* Zero-advance glyph + deterministic overdraw ('A' blits over 'W').
     * extent width is the advance sum (4), the ink box is 4 wide too. */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 2, 1, "WA", 2, &m) ==
          D2R_USER32_TEXT_OK);
    {
        static const uint8_t want[SH][SW] = {
            { 0, 0,    0,    0,    0,    0, 0, 0, 0, 0 },
            { 0, 0,    0x41, 0x62, 0x43, 0, 0, 0, 0, 0 },
            { 0, 0,    0x63, 0x45, 0x46, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        };
        expect_screen(want);
    }
    CHECK(d2r_user32_text_extent(&g_ctx, "WA", 2, &cx, &cy) ==
          D2R_USER32_TEXT_OK);
    CHECK(cx == 4 && cy == 2);

    /* Unknown glyph: SKIP (nothing drawn, advance 0). */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 2, 1, "AX", 2, &m) ==
          D2R_USER32_TEXT_OK);
    CHECK(m.cells == 1 && m.misses == 1 && m.width == 4);
    {
        static const uint8_t want[SH][SW] = {
            { 0, 0,    0,    0,    0,    0, 0, 0, 0, 0 },
            { 0, 0,    0x41, 0,    0x43, 0, 0, 0, 0, 0 },
            { 0, 0,    0,    0x45, 0x46, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        };
        expect_screen(want);
    }

    /* Empty: success, no pixels, zero extent (Win32 cb==0 parity). */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 2, 1, NULL, 0, &m) ==
          D2R_USER32_TEXT_OK);
    CHECK(m.width == 0 && m.height == 0 && m.cells == 0);
    expect_bg_all();
    cx = cy = 99;
    CHECK(d2r_user32_text_extent(&g_ctx, NULL, 0, &cx, &cy) ==
          D2R_USER32_TEXT_OK);
    CHECK(cx == 0 && cy == 0);

    /* Determinism: byte-identical re-render. */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 2, 1, "AB", 2, NULL) ==
          D2R_USER32_TEXT_OK);
    {
        uint8_t first[sizeof surfmem];
        memcpy(first, surfmem, sizeof first);
        fill_bg();
        CHECK(d2r_user32_text_out(&g_ctx, 2, 1, "AB", 2, NULL) ==
              D2R_USER32_TEXT_OK);
        CHECK(memcmp(first, surfmem, sizeof first) == 0);
    }

    /* Clipping: negative x keeps the visible columns only. */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, -1, 0, "A", 1, NULL) ==
          D2R_USER32_TEXT_OK);
    CHECK(surfmem[0 * SP + 0] == BG);      /* -1 clipped                */
    CHECK(surfmem[0 * SP + 1] == 0x43);
    CHECK(surfmem[1 * SP + 0] == 0x45);
    CHECK(surfmem[1 * SP + 1] == 0x46);
    CHECK(surfmem[0 * SP + 2] == BG);

    /* Clipping: negative y. */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 0, -1, "A", 1, NULL) ==
          D2R_USER32_TEXT_OK);
    CHECK(surfmem[0] == BG);
    CHECK(surfmem[1] == 0x45);
    CHECK(surfmem[2] == 0x46);
    CHECK(surfmem[SP] == BG);

    /* Clipping: right/bottom edge, then fully outside. */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, 8, 4, "AB", 2, NULL) ==
          D2R_USER32_TEXT_OK);
    CHECK(surfmem[4 * SP + 8] == 0x41);    /* 'A' col 8 only            */
    CHECK(surfmem[5 * SP + 8] == BG);
    CHECK(surfmem[4 * SP + 9] == BG);      /* rest clipped              */
    fill_bg();
    CHECK(d2r_user32_text_out(&g_ctx, SW + 2, 0, "AB", 2, NULL) ==
          D2R_USER32_TEXT_OK);
    expect_bg_all();                       /* 'B' pen 14: fully outside */

    /* Argument errors: no pixels, documented codes. */
    fill_bg();
    CHECK(d2r_user32_text_out(NULL, 0, 0, "A", 1, NULL) ==
          D2R_USER32_TEXT_ERR_ARG);
    CHECK(d2r_user32_text_out(&g_ctx, 0, 0, "A", -2, NULL) ==
          D2R_USER32_TEXT_ERR_ARG);
    {
        d2r_user32_text_ctx bad = g_ctx;
        bad.font = NULL;
        CHECK(d2r_user32_text_out(&bad, 0, 0, "A", 1, NULL) ==
              D2R_USER32_TEXT_ERR_NO_FONT);
        bad = g_ctx;
        bad.sheet = NULL;
        CHECK(d2r_user32_text_extent(&bad, "A", 1, NULL, NULL) ==
              D2R_USER32_TEXT_ERR_NO_FONT);
        bad = g_ctx;
        bad.surface = NULL;
        CHECK(d2r_user32_text_out(&bad, 0, 0, "A", 1, NULL) ==
              D2R_USER32_TEXT_ERR_ARG);
    }
    expect_bg_all();

    /* Over-cap text fails without drawing. */
    {
        char big[D2R_USER32_TEXT_MAX + 1];
        memset(big, 'A', sizeof big);
        CHECK(d2r_user32_text_out(&g_ctx, 0, 0, big, (int32_t)sizeof big,
                                  NULL) == D2R_USER32_TEXT_ERR_TOO_LONG);
        expect_bg_all();
    }

    /* Key-addressed draw: identical bytes to the raw draw; misses and a
     * missing table are ERR_KEY (never a silent raw fallback). */
    fill_bg();
    CHECK(d2r_user32_text_out_key(&g_ctx, 2, 1, "MenuStart", &m) ==
          D2R_USER32_TEXT_OK);
    CHECK(m.width == 7 && m.height == 3);
    expect_ab_at_2_1();
    CHECK(d2r_user32_text_extent_key(&g_ctx, "MenuStart", &cx, &cy) ==
          D2R_USER32_TEXT_OK);
    CHECK(cx == 7 && cy == 3);
    fill_bg();
    CHECK(d2r_user32_text_out_key(&g_ctx, 0, 0, "Blank", NULL) ==
          D2R_USER32_TEXT_OK); /* empty value: nothing drawn, success   */
    expect_bg_all();
    CHECK(d2r_user32_text_out_key(&g_ctx, 0, 0, "Nope", NULL) ==
          D2R_USER32_TEXT_ERR_KEY);
    CHECK(d2r_user32_text_extent_key(&g_ctx, NULL, &cx, &cy) ==
          D2R_USER32_TEXT_ERR_KEY);
    {
        d2r_user32_text_ctx notbl = g_ctx;
        notbl.strings = NULL;
        CHECK(d2r_user32_text_out_key(&notbl, 0, 0, "MenuStart", NULL) ==
              D2R_USER32_TEXT_ERR_KEY);
        CHECK(d2r_user32_text_extent_key(&notbl, "MenuStart", &cx, &cy) ==
              D2R_USER32_TEXT_ERR_KEY);
    }

    /* Remap: shift +0x10, transparency preserved (bg survives the 0
     * cells; the 0x77 background is never a blit source). */
    fill_bg();
    {
        uint8_t remap[256];
        d2r_user32_text_ctx rctx = g_ctx;
        CHECK(d2r_font_raster_shift_remap(remap, 0x10) ==
              D2R_FONT_RASTER_OK);
        rctx.remap = remap;
        CHECK(d2r_user32_text_out(&rctx, 2, 1, "AB", 2, NULL) ==
              D2R_USER32_TEXT_OK);
    }
    {
        static const uint8_t want[SH][SW] = {
            { 0, 0,    0,    0,    0,    0, 0,    0, 0, 0 },
            { 0, 0,    0x51, 0,    0x53, 0, 0x61, 0x62, 0, 0 },
            { 0, 0,    0,    0x55, 0x56, 0, 0,    0x64, 0, 0 },
            { 0, 0,    0,    0,    0,    0, 0x65, 0,    0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        };
        expect_screen(want);
    }

    /* errstr sanity. */
    CHECK(strcmp(d2r_user32_text_errstr(D2R_USER32_TEXT_OK), "ok") == 0);
    CHECK(strcmp(d2r_user32_text_errstr(12345), "unknown error") == 0);
}

/* ------------------------------------------------------------------ *
 * Context table
 * ------------------------------------------------------------------ */

static void test_table(void) {
    d2r_user32_text_ctx ctx;
    d2r_user32_text_ctx_init(&ctx, &font, &sheet, &surf, sizeof surfmem,
                             scratch, sizeof scratch);

    CHECK(d2r_user32_text_attached() == 1); /* attach_default ran      */

    /* Re-attach replaces, count stays. */
    ctx.line_height = 9;
    CHECK(d2r_user32_text_attach(HDC1, &ctx) == D2R_USER32_TEXT_OK);
    CHECK(d2r_user32_text_attached() == 1);
    ctx.line_height = 3;
    CHECK(d2r_user32_text_attach(HDC1, &ctx) == D2R_USER32_TEXT_OK);

    /* Invalid contexts are refused. */
    {
        d2r_user32_text_ctx bad = ctx;
        bad.font = NULL;
        CHECK(d2r_user32_text_attach(HDC1 + 40u, &bad) ==
              D2R_USER32_TEXT_ERR_ARG);
        bad = ctx;
        bad.scratch = NULL;
        CHECK(d2r_user32_text_attach(HDC1 + 40u, &bad) ==
              D2R_USER32_TEXT_ERR_ARG);
        CHECK(d2r_user32_text_attach(HDC1 + 40u, NULL) ==
              D2R_USER32_TEXT_ERR_ARG);
    }

    /* Fill the rest; one over capacity fails; detach frees a slot. */
    for (uint32_t i = 2; i <= D2R_USER32_TEXT_MAX_DC; i++)
        CHECK(d2r_user32_text_attach(HDC1 + 4u * i, &ctx) ==
              D2R_USER32_TEXT_OK);
    CHECK(d2r_user32_text_attached() == D2R_USER32_TEXT_MAX_DC);
    CHECK(d2r_user32_text_attach(HDC1 + 4u * (D2R_USER32_TEXT_MAX_DC + 1u),
                                 &ctx) == D2R_USER32_TEXT_ERR_SLOTS);
    CHECK(d2r_user32_text_detach(HDC1 + 8u) == D2R_USER32_TEXT_OK);
    CHECK(d2r_user32_text_attach(HDC1 + 4u * (D2R_USER32_TEXT_MAX_DC + 1u),
                                 &ctx) == D2R_USER32_TEXT_OK);

    /* Detach: unknown handle is an error, twice-detach errors. */
    CHECK(d2r_user32_text_detach(0xDEAD0000u) ==
          D2R_USER32_TEXT_ERR_NO_CONTEXT);
    CHECK(d2r_user32_text_detach(HDC1 + 8u) ==
          D2R_USER32_TEXT_ERR_NO_CONTEXT);

    d2r_user32_text_reset();
    CHECK(d2r_user32_text_attached() == 0);
    CHECK(d2r_user32_text_detach(HDC1) == D2R_USER32_TEXT_ERR_NO_CONTEXT);
    attach_default();
}

/* ------------------------------------------------------------------ *
 * Guest-shaped Win32 bodies over a real arena
 * ------------------------------------------------------------------ */

#define ARENA 0x00040000u
#define A_STR  0x00010000u
#define A_AB2  0x00010100u /* "A B"                       */
#define A_SIZE 0x00010200u
#define A_RECT 0x00010300u

static void gputs(d2r_memory *mem, uint32_t addr, const char *s) {
    for (size_t i = 0; i <= strlen(s); i++)
        d2r_store8(mem, addr + (uint32_t)i, (uint8_t)s[i], 0);
}

static void grect(d2r_memory *mem, uint32_t addr, int32_t l, int32_t t,
                  int32_t r, int32_t b) {
    d2r_store32(mem, addr, (uint32_t)l, 0);
    d2r_store32(mem, addr + 4u, (uint32_t)t, 0);
    d2r_store32(mem, addr + 8u, (uint32_t)r, 0);
    d2r_store32(mem, addr + 12u, (uint32_t)b, 0);
}

static void test_guest(d2r_memory *mem) {
    gputs(mem, A_STR, "AB");
    gputs(mem, A_AB2, "A B");
    grect(mem, A_RECT, 1, 1, 11, 7);

    /* TextOutA: exact bytes, count and NUL-terminated forms agree. */
    fill_bg();
    CHECK(d2r_user32_text_textout_a(mem, HDC1, 2, 1, A_STR, 2) == 1);
    expect_ab_at_2_1();
    fill_bg();
    CHECK(d2r_user32_text_textout_a(mem, HDC1, 2, 1, A_STR, -1) == 1);
    expect_ab_at_2_1();

    /* cb == 0: success, nothing drawn (Win32 parity), even at addr 0. */
    fill_bg();
    CHECK(d2r_user32_text_textout_a(mem, HDC1, 2, 1, 0, 0) == 1);
    expect_bg_all();

    /* Unmapped string / no arena / bad handle: 0, surface untouched. */
    CHECK(d2r_user32_text_textout_a(mem, HDC1, 2, 1, 0xF0000000u, 2) == 0);
    CHECK(d2r_user32_text_textout_a(NULL, HDC1, 2, 1, A_STR, 2) == 0);
    CHECK(d2r_user32_text_textout_a(mem, HDC2, 2, 1, A_STR, 2) == 0);
    expect_bg_all();

    /* GetTextExtentPoint32A: SIZE {7,3} as two guest i32 dwords. */
    d2r_store32(mem, A_SIZE, 0xDEADBEEFu, 0);
    d2r_store32(mem, A_SIZE + 4u, 0xDEADBEEFu, 0);
    CHECK(d2r_user32_text_gettextextentpoint32_a(mem, HDC1, A_STR, 2,
                                                 A_SIZE) == 1);
    CHECK(d2r_load32(mem, A_SIZE, 0) == 7);
    CHECK(d2r_load32(mem, A_SIZE + 4u, 0) == 3);
    CHECK(d2r_user32_text_gettextextentpoint32_a(mem, HDC1, A_STR, 2,
                                                 0) == 0);
    CHECK(d2r_user32_text_gettextextentpoint32_a(mem, HDC2, A_STR, 2,
                                                 A_SIZE) == 0);

    /* ExtTextOutA: no clip box behaves like TextOutA. */
    fill_bg();
    CHECK(d2r_user32_text_exttextout_a(mem, HDC1, 2, 1, 0, 0, A_STR, 2,
                                       0) == 1);
    expect_ab_at_2_1();

    /* ETO_CLIPPED: box (0,0)-(4,6) shows only 'A' columns 2..3 (frame
     * col 4 falls outside the 4-wide view; 'B' pen 6 is fully out). */
    fill_bg();
    grect(mem, A_RECT, 0, 0, 4, 6);
    CHECK(d2r_user32_text_exttextout_a(mem, HDC1, 2, 1, D2R_ETO_CLIPPED,
                                       A_RECT, A_STR, 2, 0) == 1);
    {
        static const uint8_t want[SH][SW] = {
            { 0, 0, 0,    0,    0, 0, 0, 0, 0, 0 },
            { 0, 0, 0x41, 0,    0, 0, 0, 0, 0, 0 },
            { 0, 0, 0,    0x45, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        };
        expect_screen(want);
    }

    /* ETO_CLIPPED with rect 0 fails. */
    CHECK(d2r_user32_text_exttextout_a(mem, HDC1, 2, 1, D2R_ETO_CLIPPED, 0,
                                       A_STR, 2, 0) == 0);

    /* DrawTextA plain: draws at the rect top-left, returns the height
     * (1 line * line advance 3). */
    fill_bg();
    grect(mem, A_RECT, 1, 1, 11, 7);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 2, A_RECT, 0) == 3);
    {
        static const uint8_t want[SH][SW] = {
            { 0,    0,    0,    0,    0,    0,    0,    0, 0, 0 },
            { 0,    0x41, 0,    0x43, 0,    0x51, 0x52, 0,    0, 0 },
            { 0,    0,    0x45, 0x46, 0,    0,    0x54, 0,    0, 0 },
            { 0,    0,    0,    0,    0,    0x55, 0,    0,    0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        };
        expect_screen(want);
    }

    /* DT_CALCRECT: no pixels, rect.right/bottom = left+7 / top+3. */
    fill_bg();
    grect(mem, A_RECT, 1, 1, 11, 7);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 2, A_RECT,
                                      D2R_DT_CALCRECT) == 3);
    CHECK(d2r_load32(mem, A_RECT, 0) == 1);
    CHECK(d2r_load32(mem, A_RECT + 4u, 0) == 1);
    CHECK(d2r_load32(mem, A_RECT + 8u, 0) == 8);
    CHECK(d2r_load32(mem, A_RECT + 12u, 0) == 4);
    expect_bg_all();

    /* DT_SINGLELINE|DT_CENTER in a 10-wide rect: x = (10-7)/2 = 1. */
    fill_bg();
    grect(mem, A_RECT, 0, 0, 10, 6);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 2, A_RECT,
                                      D2R_DT_SINGLELINE |
                                          D2R_DT_CENTER) == 3);
    CHECK(surfmem[0] == BG && surfmem[1] == 0x41 && surfmem[3] == 0x43);
    CHECK(surfmem[5] == 0x51 && surfmem[6] == 0x52);

    /* DT_SINGLELINE|DT_VCENTER in a 6-tall rect: y = (6-3)/2 = 1. */
    fill_bg();
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 2, A_RECT,
                                      D2R_DT_SINGLELINE |
                                          D2R_DT_VCENTER) == 3);
    CHECK(surfmem[0] == BG && surfmem[SP] == 0x41);
    CHECK(surfmem[2 * SP + 1] == 0x45);

    /* DT_RIGHT: x = 10 - 7 = 3. */
    fill_bg();
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 2, A_RECT,
                                      D2R_DT_SINGLELINE | D2R_DT_RIGHT) ==
          3);
    CHECK(surfmem[3] == 0x41 && surfmem[5] == 0x43);
    CHECK(surfmem[7] == 0x51);

    /* Multiline "A\nB": line 0 at rect top, line 1 at +advance(3);
     * height = 2*3 = 6. */
    fill_bg();
    grect(mem, A_RECT, 0, 0, 10, 8);
    gputs(mem, A_STR, "A\nB");
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 3, A_RECT, 0) ==
          6);
    CHECK(surfmem[0] == 0x41 && surfmem[2] == 0x43);
    CHECK(surfmem[SP + 2] == 0x46);
    CHECK(surfmem[3 * SP] == 0x51 && surfmem[3 * SP + 1] == 0x52);
    CHECK(surfmem[5 * SP] == 0x55);
    gputs(mem, A_STR, "AB");

    /* Multiline + DT_CALCRECT: widest line wins, height counts lines.
     * ("A\nB" is still live from the plain multiline case.) */
    grect(mem, A_RECT, 2, 1, 12, 9);
    gputs(mem, A_STR, "A\nB");
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 3, A_RECT,
                                      D2R_DT_CALCRECT) == 6);
    CHECK(d2r_load32(mem, A_RECT + 8u, 0) == 6);  /* 2 + max line (A=4) */
    CHECK(d2r_load32(mem, A_RECT + 12u, 0) == 7); /* 1 + 2 lines * 3    */

    /* Trailing '\n' counts an empty second line. */
    fill_bg();
    gputs(mem, A_STR, "A\n");
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 2, A_RECT, 0) ==
          6);
    gputs(mem, A_STR, "AB");

    /* DT_SINGLELINE does NOT split: the '\n' byte is a glyph miss and
     * the height is one line. */
    fill_bg();
    grect(mem, A_RECT, 0, 0, 10, 8);
    gputs(mem, A_STR, "A\nB");
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 3, A_RECT,
                                      D2R_DT_SINGLELINE) == 3);
    CHECK(surfmem[0] == 0x41);
    CHECK(surfmem[3 * SP] == BG);          /* 'B' drew at pen, line 0   */
    CHECK(surfmem[4] == 0x51);             /* 'A'(4) + '\n' miss(0)     */
    gputs(mem, A_STR, "AB");

    /* Space is not in the font: SKIP with 0 advance ("A B" == "AB"). */
    fill_bg();
    CHECK(d2r_user32_text_textout_a(mem, HDC1, 2, 1, A_AB2, 3) == 1);
    expect_ab_at_2_1();

    /* Empty guest string: the stub parity makes DrawTextA fail 0 for an
     * empty string in BOTH count forms (count 0 and -1). */
    fill_bg();
    gputs(mem, A_STR, "");
    grect(mem, A_RECT, 0, 0, 10, 6);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 0, A_RECT, 0) ==
          0);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, -1, A_RECT, 0) ==
          0);
    expect_bg_all();
    gputs(mem, A_STR, "AB");

    /* Bad rect (unmapped) and NULL text fail without drawing. */
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, 2, 0xF0000000u,
                                      0) == 0);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, 0, 2, A_RECT, 0) == 0);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC1, A_STR, -2, A_RECT, 0) ==
          0);
    expect_bg_all();

    /* Scratch too short: raster refuses before any pixel is written. */
    {
        d2r_user32_text_ctx small;
        uint8_t tiny[4];
        d2r_user32_text_ctx_init(&small, &font, &sheet, &surf,
                                 sizeof surfmem, tiny, sizeof tiny);
        CHECK(d2r_user32_text_attach(0x00021000u, &small) ==
              D2R_USER32_TEXT_OK);
        CHECK(d2r_user32_text_textout_a(mem, 0x00021000u, 2, 1, A_STR,
                                        2) == 0);
        expect_bg_all();
        CHECK(d2r_user32_text_detach(0x00021000u) == D2R_USER32_TEXT_OK);
    }

    /* Over-cap guest text fails (module cap, Win32-style). */
    {
        uint32_t big = 0x00020000u;
        for (uint32_t i = 0; i <= D2R_USER32_TEXT_MAX; i++)
            d2r_store8(mem, big + i, 'A', 0);
        CHECK(d2r_user32_text_textout_a(mem, HDC1, 0, 0, big,
                                        D2R_USER32_TEXT_MAX + 1) == 0);
        expect_bg_all();
    }
}

/* ------------------------------------------------------------------ *
 * DrawTextA no-context fallback == the user32shim stub exactly
 * ------------------------------------------------------------------ */

static void test_fallback(d2r_memory *mem) {
    uint32_t a = 0x00030000u;
    grect(mem, A_RECT, 5, 6, 7, 8);
    gputs(mem, a, "AB");
    CHECK(d2r_user32_text_draw_text_a(mem, HDC2, a, 2, A_RECT, 0) == 16);
    CHECK(d2r_load32(mem, A_RECT + 8u, 0) == 7);  /* rect untouched    */
    CHECK(d2r_load32(mem, A_RECT + 12u, 0) == 8);
    gputs(mem, a, "A\nB");
    CHECK(d2r_user32_text_draw_text_a(mem, HDC2, a, 3, A_RECT, 0) == 32);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC2, 0, 2, A_RECT, 0) == 0);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC2, a, 2, 0, 0) == 0);
    CHECK(d2r_user32_text_draw_text_a(NULL, HDC2, a, 2, A_RECT, 0) == 0);
    CHECK(d2r_user32_text_draw_text_a(mem, HDC2, 0xF0000000u, 5, A_RECT,
                                      0) == 0);
}

/* ------------------------------------------------------------------ *
 * Registrar rows + shim-fn marshaling through a stack d2r_cpu
 * ------------------------------------------------------------------ */

static void test_registrar(d2r_memory *mem) {
    uint32_t n = 0;
    const d2r_user32_text_adapter *t = d2r_user32_text_adapter_table(&n);
    CHECK(n == 4);
    CHECK(t != NULL);
    CHECK(strcmp(t[0].name, "TextOutA") == 0 && t[0].nargs == 5);
    CHECK(strcmp(t[1].name, "ExtTextOutA") == 0 && t[1].nargs == 8);
    CHECK(strcmp(t[2].name, "GetTextExtentPoint32A") == 0 &&
          t[2].nargs == 4);
    CHECK(strcmp(t[3].name, "DrawTextA") == 0 && t[3].nargs == 5);
    for (uint32_t i = 0; i < n; i++)
        CHECK(t[i].conv == D2R_CONV_STDCALL && t[i].fn != NULL);

    CHECK(d2r_register_user32_text() == 4);

    /* Marshal smoke: run the TextOutA row the way the dispatcher would
     * (raw stack dwords, result in EAX). */
    {
        d2r_cpu cpu;
        uint32_t args[5];
        d2r_cpu_init(&cpu, mem);
        args[0] = HDC1;
        args[1] = (uint32_t)2;
        args[2] = (uint32_t)1;
        args[3] = A_STR;
        args[4] = 2;
        fill_bg();
        CHECK(t[0].fn(&cpu, args) == 1);
        expect_ab_at_2_1();

        /* DrawTextA row with the never-attached DC: legacy fallback. */
        args[0] = HDC2;
        args[1] = A_STR;
        args[2] = (uint32_t)2;
        args[3] = A_RECT;
        args[4] = 0;
        CHECK(t[3].fn(&cpu, args) == 16);
    }
}

/* ------------------------------------------------------------------ */

int main(void) {
    d2r_memory *mem = d2r_mem_create(ARENA);
    if (!mem) {
        printf("SKIP: no arena available\n");
        return 0;
    }

    build_fixtures();
    attach_default();

    test_native();
    test_table();
    test_guest(mem);
    test_fallback(mem);
    test_registrar(mem);

    d2r_user32_text_reset();
    d2r_dc6_free(&sheet);
    d2r_mem_destroy(mem);

    if (failed) {
        printf("user32_text_adapters: FAIL (%u checks, %u failures)\n",
               checks, failed);
        return 1;
    }
    printf("user32_text_adapters: PASS (%u checks)\n", checks);
    return 0;
}
