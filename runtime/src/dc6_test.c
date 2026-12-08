/* dc6_test.c — correctness + robustness for the DC6 decoder (d2r/dc6.h).
 *
 * Synthetic fixtures are hand-encoded here (RLE written byte by byte), so
 * the expected pixels are exact, not round-tripped through the same code:
 *   1. 5x3 frame with transparent runs + opaque runs (bottom-up storage)
 *   2. shared-frame-pointer trap: two frames, one RLE payload, duplicate
 *      pointers — both decode to the same pixels (D2CMP seeks by pointer)
 *   3. flipped (top-down) storage
 *   4. malformed input: truncation at EVERY byte offset and per-byte
 *      garbling must never crash (run under ASan/UBSan via make runtime)
 *
 * Real-asset smoke (skipped when run without arguments by `make runtime`):
 *   build/dc6_test <file.dc6> <pal.dat> <out.ppm> [frame]
 * decodes one frame, applies the palette, writes a binary PPM and prints
 * dimensions + an FNV-1a hash of the index buffer (cross-check target for
 * tools/celview.py).
 */
#include "d2r/dc6.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities
 * ------------------------------------------------------------------ */

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

typedef struct {
    uint8_t *buf;
    size_t   len, cap;
} vec;

static void vec_put(vec *v, const void *p, size_t n) {
    if (v->len + n > v->cap) {
        v->cap = (v->len + n) * 2 + 64;
        v->buf = (uint8_t *)realloc(v->buf, v->cap);
    }
    memcpy(v->buf + v->len, p, n);
    v->len += n;
}

static void put_u32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (8u * i));
}

static void vec_u32(vec *v, uint32_t x) {
    uint8_t bytes[4];
    put_u32(bytes, x);
    vec_put(v, bytes, sizeof bytes);
}

static void vec_free(vec *v) { free(v->buf); v->buf = NULL; v->len = v->cap = 0; }

/* ------------------------------------------------------------------ *
 * DC6 encoder (test side): one frame from an 8-bit index image
 * ------------------------------------------------------------------ */

typedef struct {
    uint32_t flipped, w, h;
    int32_t  ox, oy;
    const uint8_t *img; /* w*h indices, row-major top-down; NULL = shared */
} test_frame;

/* RLE one scanline (opaque/transparent runs + end-of-line). */
static void rle_line(vec *v, const uint8_t *row, uint32_t w) {
    uint32_t x = 0;
    while (x < w) {
        if (row[x] == 0) {
            uint32_t run = 0;
            while (x + run < w && row[x + run] == 0 && run < 0x7F) run++;
            vec_put(v, &(uint8_t){ (uint8_t)(0x80 | run) }, 1);
            x += run;
        } else {
            uint32_t run = 0;
            while (x + run < w && row[x + run] != 0 && run < 0x7F) run++;
            vec_put(v, &(uint8_t){ (uint8_t)run }, 1);
            vec_put(v, row + x, run);
            x += run;
        }
    }
    vec_put(v, &(uint8_t){ 0x80 }, 1); /* end of line */
}

/* Assemble a whole DC6 file. `shared_with` makes frame i reuse frame j's
 * bytes via a duplicate frame pointer (the DC6 trap under test). */
static void build_dc6(vec *out, const test_frame *fr, uint32_t nframes,
                      const int *shared_with) {
    vec data = { 0, 0, 0 };
    long *data_at = (long *)calloc(nframes, sizeof(long));

    vec head = { 0, 0, 0 };
    vec_u32(&head, 6);    /* version */
    vec_u32(&head, 1);    /* flags */
    vec_u32(&head, 1);    /* encoding */
    vec_u32(&head, 0);    /* termination */
    vec_u32(&head, 1);    /* directions */
    vec_u32(&head, nframes);
    const uint32_t ptr_table_at = head.len;
    for (uint32_t i = 0; i < nframes; i++) vec_u32(&head, 0); /* patched */

    for (uint32_t i = 0; i < nframes; i++) {
        if (shared_with && shared_with[i] >= 0) {
            data_at[i] = data_at[shared_with[i]];
            continue;
        }
        data_at[i] = (long)data.len;
        vec_u32(&data, fr[i].flipped);
        vec_u32(&data, fr[i].w);
        vec_u32(&data, fr[i].h);
        vec_u32(&data, (uint32_t)fr[i].ox);
        vec_u32(&data, (uint32_t)fr[i].oy);
        vec_u32(&data, 0);  /* unknown */
        vec_u32(&data, 0);  /* next block */
        /* RLE payload: storage order = bottom-up unless flipped */
        long count_at = (long)data.len;
        vec_u32(&data, 0);  /* length patched */
        long rle_at = (long)data.len;
        if (fr[i].flipped) {
            for (uint32_t y = 0; y < fr[i].h; y++)
                rle_line(&data, fr[i].img + (size_t)y * fr[i].w, fr[i].w);
        } else {
            for (long y = (long)fr[i].h - 1; y >= 0; y--)
                rle_line(&data, fr[i].img + (size_t)y * fr[i].w, fr[i].w);
        }
        uint32_t rle_len = (uint32_t)((long)data.len - rle_at);
        put_u32(data.buf + count_at, rle_len);
        vec_put(&data, "\0\0\0", 3); /* frame terminator */
    }

    vec_put(out, head.buf, head.len);
    /* patch pointer table */
    for (uint32_t i = 0; i < nframes; i++) {
        uint32_t p = (uint32_t)(head.len + data_at[i]);
        put_u32(out->buf + ptr_table_at + (size_t)i * 4, p);
    }
    vec_put(out, data.buf, data.len);
    free(head.buf);
    free(data.buf);
    free(data_at);
}

static void expect_pixels(const char *what, const uint8_t *got,
                          const uint8_t *want, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            fprintf(stderr, "%s: pixel %u: got %u want %u\n", what, i,
                    got[i], want[i]);
            abort();
        }
    }
}

/* ------------------------------------------------------------------ *
 * 1. basic frame: transparent + opaque runs, bottom-up storage
 * ------------------------------------------------------------------ */
static void test_basic(void) {
    /* 5x3: row-major top-down; 0 = transparent */
    static const uint8_t img[15] = {
        0, 7, 7, 7, 0,
        0, 0, 9, 0, 0,
        3, 3, 3, 3, 3,
    };
    test_frame f = { 0, 5, 3, -2, 10, img };
    vec file = { 0, 0, 0 };
    build_dc6(&file, &f, 1, NULL);

    d2r_dc6 dc;
    int rc = d2r_dc6_parse(&dc, file.buf, file.len);
    if (rc != D2R_DC6_OK) {
        fprintf(stderr, "parse failed: %s\n", d2r_dc6_errstr(rc));
        abort();
    }
    assert(dc.frame_count == 1);
    assert(dc.frames[0].width == 5 && dc.frames[0].height == 3);
    assert(dc.frames[0].offset_x == -2 && dc.frames[0].offset_y == 10);

    uint8_t out[15];
    long n = d2r_dc6_decode_frame(&dc, 0, out, sizeof out);
    assert(n == 15);
    expect_pixels("basic", out, img, 15);
    assert(out[1] == 7 && out[7] == 9 && out[10] == 3 && out[0] == 0);

    d2r_dc6_free(&dc);
    vec_free(&file);
    puts("dc6: basic decode exact");
}

/* ------------------------------------------------------------------ *
 * 2. shared frame pointer: two headers, one payload
 * ------------------------------------------------------------------ */
static void test_shared_pointer(void) {
    static const uint8_t img[8] = {
        1, 0, 0, 4,
        0, 0, 0, 0,
    };
    test_frame frames[2] = {
        { 0, 4, 2, 0, 0, img },
        { 0, 4, 2, 40, 5, NULL }, /* same w/h, different placement */
    };
    int shared[2] = { -1, 0 };
    vec file = { 0, 0, 0 };
    build_dc6(&file, frames, 2, shared);

    d2r_dc6 dc;
    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_OK);
    assert(dc.frame_count == 2);
    /* both pointers lead to the SAME bytes */
    assert(dc.frame_pointers[0] == dc.frame_pointers[1]);

    uint8_t a[8], b[8];
    assert(d2r_dc6_decode_frame(&dc, 0, a, sizeof a) == 8);
    assert(d2r_dc6_decode_frame(&dc, 1, b, sizeof b) == 8);
    expect_pixels("shared", b, img, 8);
    expect_pixels("shared-vs-first", b, a, 8);

    d2r_dc6_free(&dc);
    vec_free(&file);
    puts("dc6: shared frame pointer decodes through both entries");
}

/* ------------------------------------------------------------------ *
 * 3. flipped (top-down) frame
 * ------------------------------------------------------------------ */
static void test_flipped(void) {
    static const uint8_t img[12] = {
        5, 5, 0, 0,
        5, 0, 6, 0,
        5, 5, 5, 5,
    };
    test_frame f = { 1, 4, 3, 1, 1, img }; /* flipped = 1 */
    vec file = { 0, 0, 0 };
    build_dc6(&file, &f, 1, NULL);

    d2r_dc6 dc;
    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_OK);
    assert(dc.frames[0].flipped == 1);
    uint8_t out[12];
    assert(d2r_dc6_decode_frame(&dc, 0, out, sizeof out) == 12);
    expect_pixels("flipped", out, img, 12);
    d2r_dc6_free(&dc);
    vec_free(&file);
    puts("dc6: flipped (top-down) storage decodes exact");
}

/* ------------------------------------------------------------------ *
 * 4. malformed input: truncation + garbling at every offset
 * ------------------------------------------------------------------ */
static void exercise(const uint8_t *buf, size_t len) {
    /* Whatever happens, this must not crash. */
    d2r_dc6 dc;
    int rc = d2r_dc6_parse(&dc, buf, len);
    if (rc != D2R_DC6_OK) return;
    uint8_t out[4096];
    for (uint32_t i = 0; i < dc.frame_count && i < 64; i++) {
        (void)d2r_dc6_decode_frame(&dc, i, out, sizeof out);
    }
    d2r_dc6_free(&dc);
}

/* Hand-written streams cover short/empty rows, literal palette index zero,
 * maximum skip length, and writes only within the requested canvas. */
static void test_run_boundaries(void) {
    static const uint8_t rle[] = {
        0x82, 3, 9, 0, 7, 0x80,
        0x80,
        0, 2, 3, 4, 0x81, 0x80,
    };
    static const uint8_t want[] = {
        0, 0, 9, 0, 7, 0, 0, 0, 0, 0, 3, 4, 0, 0, 0,
    };
    d2r_dc6_frame fr = { .flipped = 1, .width = 5, .height = 3,
                         .length = sizeof rle, .rle = rle };
    d2r_dc6 dc = { .frame_count = 1, .frames = &fr };
    uint8_t out[130];
    memset(out, 0xA5, sizeof out);
    assert(d2r_dc6_decode_frame(&dc, 0, out + 1, 15) == 15);
    expect_pixels("row boundaries", out + 1, want, 15);
    assert(out[0] == 0xA5 && out[16] == 0xA5);
    assert(d2r_dc6_decode_frame(&dc, 0, out, 14) == -D2R_DC6_ERR_ARG);
    assert(d2r_dc6_decode_frame(NULL, 0, out, sizeof out) < 0);
    assert(strcmp(d2r_dc6_errstr(-D2R_DC6_ERR_OVERFLOW), "rle overrun") == 0);

    static const uint8_t skip[] = { 0xFF, 0x81, 0x80 };
    fr.width = 128;
    fr.height = 1;
    fr.rle = skip;
    fr.length = sizeof skip;
    assert(d2r_dc6_decode_frame(&dc, 0, out + 1, 128) == 128);
    for (unsigned i = 1; i <= 128; i++) assert(out[i] == 0);
    assert(out[0] == 0xA5 && out[129] == 0xA5);

    static const uint8_t bad[][3] = {
        { 0x86, 0x80, 0 }, /* skip exceeds width */
        { 2, 7, 0 },      /* literal payload is truncated */
        { 1, 7, 0 },      /* no end-of-row marker */
    };
    fr.width = 5;
    for (unsigned i = 0; i < 3; i++) {
        fr.rle = bad[i];
        fr.length = 2;
        assert(d2r_dc6_decode_frame(&dc, 0, out, sizeof out) ==
               -D2R_DC6_ERR_OVERFLOW);
    }
    puts("dc6: row boundaries, transparent runs, output guards and negative errors exact");
}

static void test_multidirection(void) {
    static const uint8_t img[4][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };
    test_frame frames[4];
    for (unsigned i = 0; i < 4; i++)
        frames[i] = (test_frame){ i & 1u, 1, 2, INT32_MIN, INT32_MAX, img[i] };
    vec file = { 0, 0, 0 };
    build_dc6(&file, frames, 4, NULL);
    put_u32(file.buf + 0x10, 2);
    put_u32(file.buf + 0x14, 2);
    uint8_t saved[4];
    memcpy(saved, file.buf + 0x18, 4);
    memcpy(file.buf + 0x18, file.buf + 0x24, 4);
    memcpy(file.buf + 0x24, saved, 4); /* table order differs from payload order */
    d2r_dc6 dc;
    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_OK);
    static const unsigned order[4] = { 3, 1, 2, 0 };
    uint8_t out[2];
    for (unsigned i = 0; i < 4; i++) {
        assert(dc.frames[i].offset_x == INT32_MIN);
        assert(dc.frames[i].offset_y == INT32_MAX);
        assert(d2r_dc6_decode_frame(&dc, i, out, sizeof out) == 2);
        expect_pixels("direction/frame index", out, img[order[i]], 2);
    }
    d2r_dc6_free(&dc);
    assert(dc.data == NULL && dc.frames == NULL && dc.frame_count == 0);
    d2r_dc6_free(&dc);
    vec_free(&file);
    uint8_t *bytes = (uint8_t *)1;
    size_t len = 1;
    memset(&dc, 0xA5, sizeof dc);
    assert(d2r_dc6_from_file(&dc, "", &bytes, &len) == D2R_DC6_ERR_TRUNCATED);
    assert(bytes == NULL && len == 0 && dc.data == NULL && dc.frames == NULL);
    d2r_dc6_free(&dc);
    puts("dc6: two directions, reordered pointers, signed extrema and output reuse exact");
}

static void test_malformed(void) {
    static const uint8_t img[16] = {
        1, 2, 3, 4,
        5, 6, 7, 8,
        9, 10, 11, 12,
        13, 14, 0, 15,
    };
    test_frame f = { 0, 4, 4, 0, 3, img };
    vec file = { 0, 0, 0 };
    build_dc6(&file, &f, 1, NULL);

    /* Truncate at every length. */
    for (size_t len = 0; len <= file.len; len++) exercise(file.buf, len);

    /* Garble every byte with a handful of values (including the vicious
     * ones: 0x7F/0x80/0xFF run controls and huge length fields). */
    static const uint8_t garble[] = { 0x00, 0x01, 0x7F, 0x80, 0xFF, 0x7A };
    for (size_t off = 0; off < file.len; off++) {
        for (size_t g = 0; g < sizeof garble; g++) {
            uint8_t saved = file.buf[off];
            file.buf[off] = garble[g];
            exercise(file.buf, file.len);
            file.buf[off] = saved;
        }
    }

    /* Targeted structural errors. */
    d2r_dc6 dc;
    assert(d2r_dc6_parse(&dc, file.buf, 3) == D2R_DC6_ERR_TRUNCATED);

    file.buf[0x10] = 0xFF; /* directions = huge */
    file.buf[0x11] = 0xFF;
    file.buf[0x12] = 0xFF;
    file.buf[0x13] = 0xFF;
    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_ERR_BAD_COUNT);
    memset(file.buf + 0x10, 0, 4);
    file.buf[0x10] = 1;

    file.buf[0x14] = 0; /* frames_per_direction = 0 */
    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_ERR_BAD_COUNT);
    file.buf[0x14] = 1;

    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_OK);
    uint32_t savedptr = dc.frame_pointers[0];
    d2r_dc6_free(&dc);

    /* Frame pointer out of range. */
    memcpy(file.buf + 0x18, "\xFF\xFF\xFF\x7F", 4);
    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_ERR_BAD_POINTER);
    put_u32(file.buf + 0x18, savedptr);

    /* Zero width frame. */
    uint8_t *w0 = (uint8_t *)malloc(file.len);
    memcpy(w0, file.buf, file.len);
    memcpy(w0 + savedptr + 4, "\0\0\0\0", 4); /* width = 0 */
    assert(d2r_dc6_parse(&dc, w0, file.len) == D2R_DC6_ERR_BAD_DIM);
    free(w0);

    /* RLE overrun: scanline runs past the canvas width. */
    uint8_t *bad = (uint8_t *)malloc(file.len);
    memcpy(bad, file.buf, file.len);
    memcpy(bad + savedptr + 32, "\x10\x01", 2); /* opaque run of 16 > w=4 */
    assert(d2r_dc6_parse(&dc, bad, file.len) == D2R_DC6_OK);
    uint8_t out[16];
    assert(d2r_dc6_decode_frame(&dc, 0, out, sizeof out) ==
           -D2R_DC6_ERR_OVERFLOW);
    d2r_dc6_free(&dc);
    free(bad);

    /* Undersized output buffer. */
    assert(d2r_dc6_parse(&dc, file.buf, file.len) == D2R_DC6_OK);
    assert(d2r_dc6_decode_frame(&dc, 0, out, 3) == -D2R_DC6_ERR_ARG);
    assert(d2r_dc6_decode_frame(&dc, 99, out, sizeof out) == -D2R_DC6_ERR_ARG);
    d2r_dc6_free(&dc);

    vec_free(&file);
    puts("dc6: malformed input (truncation+garble at every byte) handled");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke: build/dc6_test FILE.dc6 PAL.dat OUT.ppm [frame]
 * ------------------------------------------------------------------ */

static int smoke(int argc, char **argv) {
    if (argc < 4) return 0;

    const char *dc6_path = argv[1];
    const char *pal_path = argv[2];
    const char *ppm_path = argv[3];
    uint32_t frame = argc > 4 ? (uint32_t)strtoul(argv[4], NULL, 0) : 0;

    uint8_t palbuf[768];
    FILE *pf = fopen(pal_path, "rb");
    if (!pf || fread(palbuf, 1, 768, pf) != 768) {
        fprintf(stderr, "smoke: cannot read palette %s (skipped)\n", pal_path);
        if (pf) fclose(pf);
        return 0;
    }
    fclose(pf);
    uint32_t pal[256];
    for (int i = 0; i < 256; i++) { /* .dat is B,G,R */
        uint8_t b = palbuf[i * 3], g = palbuf[i * 3 + 1], r = palbuf[i * 3 + 2];
        pal[i] = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
    }

    uint8_t *bytes = NULL;
    size_t len = 0;
    d2r_dc6 dc;
    int rc = d2r_dc6_from_file(&dc, dc6_path, &bytes, &len);
    if (rc != D2R_DC6_OK) {
        fprintf(stderr, "smoke: %s: %s\n", dc6_path, d2r_dc6_errstr(rc));
        return 1;
    }
    if (frame >= dc.frame_count) frame = 0;
    const d2r_dc6_frame *fr = &dc.frames[frame];

    uint8_t *idx = (uint8_t *)malloc((size_t)fr->width * fr->height);
    if (!idx) { d2r_dc6_free(&dc); free(bytes); return 1; }
    long n = d2r_dc6_decode_frame(&dc, frame, idx,
                                  (size_t)fr->width * fr->height);
    if (n < 0) {
        fprintf(stderr, "smoke: decode: %s\n", d2r_dc6_errstr((int)n));
        free(idx);
        d2r_dc6_free(&dc);
        free(bytes);
        return 1;
    }

    FILE *o = fopen(ppm_path, "wb");
    if (!o) {
        perror(ppm_path);
        free(idx);
        d2r_dc6_free(&dc);
        free(bytes);
        return 1;
    }
    fprintf(o, "P6\n%u %u\n255\n", fr->width, fr->height);
    for (size_t i = 0; i < (size_t)fr->width * fr->height; i++) {
        uint32_t c = pal[idx[i]];
        uint8_t rgb[3] = { (uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16) };
        fwrite(rgb, 1, 3, o);
    }
    fclose(o);

    printf("smoke dc6 %s frame %u/%u: %ux%u at (%d,%d) flipped=%u -> %s "
           "idxhash=%08x\n",
           dc6_path, frame, dc.frame_count, fr->width, fr->height,
           fr->offset_x, fr->offset_y, fr->flipped, ppm_path,
           fnv1a(idx, (size_t)fr->width * fr->height));

    free(idx);
    d2r_dc6_free(&dc);
    free(bytes);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 4) return smoke(argc, argv);
    test_basic();
    test_shared_pointer();
    test_flipped();
    test_run_boundaries();
    test_multidirection();
    test_malformed();
    puts("runtime dc6: PASS");
    return 0;
}
