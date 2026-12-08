/* d2pal_test.c — correctness for the .dat palette + .pl2 transform loaders
 * (d2r/d2pal.h).
 *
 * Synthetic fixtures (no game data required):
 *   1. .dat: BGR byte order round-trip into packed 0xAABBGGRR.
 *   2. .pl2: full-size synthetic buffer with marker bytes at every group
 *      offset; verifies the fixed-offset map, the group/count accessors,
 *      the 256x256 blend rows, and the base palette (RGB0 there — note the
 *      opposite byte order vs .dat).
 *   3. .pl2 classic variant: 442,916-byte buffer — 12 text colors / 12
 *      shift LUTs (shifts at 0x6B624, table ends exactly at EOF); the
 *      13th shift index must fail the bounds check, not read past EOF.
 *   4. Truncation at the exact size boundary and below.
 *   5. File loader round-trip through build/ (gitignored scratch).
 *
 * Real-asset smoke (skipped when run without arguments by `make runtime`):
 *   build/d2pal_test <pal.dat> [pal.pl2]
 * loads a real palette and prints a few sample entries / group checks.
 * A real classic-variant regression (shipped loading\Pal.PL2, 442,916 B)
 * runs in-test when the sweep extract is present, SKIP with a message
 * otherwise.
 */
#include "d2r/d2pal.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * 1. .dat BGR order
 * ------------------------------------------------------------------ */
static void test_dat(void) {
    uint8_t raw[769] = { 0 };
    for (uint32_t i = 0; i < 256; i++) {
        raw[i * 3 + 0] = (uint8_t)(i);              /* blue  */
        raw[i * 3 + 1] = (uint8_t)(i * 7 + 1);      /* green */
        raw[i * 3 + 2] = (uint8_t)(255 - i);        /* red   */
    }
    d2r_palette pal;
    assert(d2r_pal_from_dat(&pal, raw, sizeof raw) == D2R_PAL_OK);
    for (uint32_t i = 0; i < 256; i++) {
        assert(d2r_rgba_r(pal.c[i]) == 255u - i);
        assert(d2r_rgba_g(pal.c[i]) == (uint8_t)(i * 7 + 1));
        assert(d2r_rgba_b(pal.c[i]) == (uint8_t)i);
        assert(d2r_rgba_a(pal.c[i]) == 0xFF);
        assert(pal.c[i] == (0xFF000000u | ((uint32_t)raw[i * 3] << 16) |
                          ((uint32_t)raw[i * 3 + 1] << 8) | raw[i * 3 + 2]));
    }
    /* extra trailing bytes are fine; short buffers are not */
    assert(d2r_pal_from_dat(&pal, raw, 769) == D2R_PAL_OK);
    assert(d2r_pal_from_dat(&pal, raw, 767) == D2R_PAL_ERR_TRUNCATED);
    assert(d2r_pal_from_dat(NULL, raw, 768) == D2R_PAL_ERR_ARG);
    puts("d2pal: .dat BGR order exact");
}

/* ------------------------------------------------------------------ *
 * 2. .pl2 fixed offsets
 * ------------------------------------------------------------------ */
static void test_pl2(void) {
    size_t n = D2R_PL2_SIZE;
    uint8_t *buf = (uint8_t *)calloc(1, n);
    assert(buf);

    /* Marker scheme: every byte inside group g, LUT l, offset o is
     * (g*13 + l + o) & 0xFF — group/LUT/offset recoverable. Offsets are
     * the documented PL2 layout (d2pal.h). */
    static const struct { size_t off, luts; } groups[] = {
        { 0x00400, 32 },  /* light level   (g=0)  */
        { 0x02400, 16 },  /* inv color     (g=1)  */
        { 0x03400, 1 },   /* selected unit (g=2)  */
        { 0x03500, 256 }, /* blend 25      (g=3)  */
        { 0x13500, 256 }, /* blend 50      (g=4)  */
        { 0x23500, 256 }, /* blend 75      (g=5)  */
        { 0x33500, 256 }, /* screen        (g=6)  */
        { 0x43500, 256 }, /* multiplicative(g=7)  */
        { 0x53500, 111 }, /* hue           (g=8)  */
        { 0x5A400, 3 },   /* tones R,G,B   (g=9)  */
        { 0x5A700, 14 },  /* unknown       (g=10) */
        { 0x5B500, 256 }, /* max component (g=11) */
        { 0x6B500, 1 },   /* darken        (g=12) */
    };
    for (size_t g = 0; g < sizeof groups / sizeof groups[0]; g++) {
        for (size_t l = 0; l < groups[g].luts; l++) {
            uint8_t *lut = buf + groups[g].off + l * 256;
            for (size_t o = 0; o < 256; o++)
                lut[o] = (uint8_t)(g * 13 + l + o);
        }
    }
    /* Distinct tone tables: adjacent byte values cannot stand in for the
     * next 256-byte table, even if a linear marker pattern would match. */
    for (uint32_t i = 0; i < 256; i++) {
        buf[0x5A400 + i] = (uint8_t)(i ^ 0xA7);
        buf[0x5A500 + i] = (uint8_t)((i * 3) ^ 0x51);
        buf[0x5A600 + i] = (uint8_t)((255 - i) ^ 0x3C);
    }
    /* base palette: entry i = (R=i, G=255-i, B=i/2, 0 pad) */
    for (uint32_t i = 0; i < 256; i++) {
        buf[i * 4 + 0] = (uint8_t)i;
        buf[i * 4 + 1] = (uint8_t)(255 - i);
        buf[i * 4 + 2] = (uint8_t)(i / 2);
        buf[i * 4 + 3] = 0;
    }
    /* text colors at 0x6B600: 13 x 3; shifts at 0x6B627: 13 x 256 */
    for (uint32_t i = 0; i < 13; i++) {
        buf[0x6B600 + i * 3 + 0] = (uint8_t)(10 + i);
        buf[0x6B600 + i * 3 + 1] = (uint8_t)(20 + i);
        buf[0x6B600 + i * 3 + 2] = (uint8_t)(30 + i);
        for (uint32_t o = 0; o < 256; o++)
            buf[0x6B627 + i * 256 + o] = (uint8_t)(i + o);
    }

    /* parse and verify every accessor */
    d2r_pl2 q;
    assert(d2r_pl2_parse(&q, buf, n) == D2R_PAL_OK);
    for (int g = 0; g < D2R_PL2_GROUP_COUNT; g++) {
        uint32_t count = 1;
        if (g == D2R_PL2_LIGHT_LEVEL) count = 32;
        else if (g == D2R_PL2_INV_COLOR) count = 16;
        else if (g == D2R_PL2_HUE) count = 111;
        else if (g == D2R_PL2_MAX_COMPONENT) count = 256;
        else if (g == D2R_PL2_TEXT_SHIFT) count = 13;
        /* selected_unit/darken/tones are 1; max_component 256 */
        for (uint32_t l = 0; l < count; l++) {
            const uint8_t *lut = d2r_pl2_lut(&q, g, l);
            assert(lut != NULL);
            (void)lut;
        }
        assert(d2r_pl2_lut(&q, g, count) == NULL); /* out of range */
    }

    /* spot-check group content through the enum API (markers: g*13+l+o) */
    assert(d2r_pl2_lut(&q, D2R_PL2_LIGHT_LEVEL, 5)[200] ==
           (uint8_t)(0 * 13 + 5 + 200));
    assert(d2r_pl2_lut(&q, D2R_PL2_INV_COLOR, 7)[1] ==
           (uint8_t)(1 * 13 + 7 + 1));
    assert(d2r_pl2_lut(&q, D2R_PL2_HUE, 110)[255] ==
           (uint8_t)(8 * 13 + 110 + 255));
    assert(q.tone_r == buf + 0x5A400);
    assert(q.tone_g == buf + 0x5A500);
    assert(q.tone_b == buf + 0x5A600);
    for (uint32_t i = 0; i < 256; i++) {
        assert(d2r_pl2_lut(&q, D2R_PL2_TONE_R, 0)[i] == (uint8_t)(i ^ 0xA7));
        assert(d2r_pl2_lut(&q, D2R_PL2_TONE_G, 0)[i] == (uint8_t)((i * 3) ^ 0x51));
        assert(d2r_pl2_lut(&q, D2R_PL2_TONE_B, 0)[i] == (uint8_t)((255 - i) ^ 0x3C));
    }
    assert(d2r_pl2_lut(&q, D2R_PL2_MAX_COMPONENT, 9)[9] ==
           (uint8_t)(11 * 13 + 9 + 9));
    assert(d2r_pl2_lut(&q, D2R_PL2_DARKEN, 0)[40] ==
           (uint8_t)(12 * 13 + 0 + 40));
    assert(d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, 12)[100] ==
           (uint8_t)(12 + 100));

    /* blend rows: row = source index, column = background index */
    assert(d2r_pl2_blend_row(&q, 50, 7) == q.blend50 + 7u * 256u);
    assert(d2r_pl2_blend_row(&q, 50, 7)[3] == (uint8_t)(4 * 13 + 7 + 3));
    assert(d2r_pl2_blend_row(&q, 25, 255)[255] ==
           (uint8_t)(3 * 13 + 255 + 255));
    assert(d2r_pl2_blend_row(&q, 75, 1)[2] == (uint8_t)(5 * 13 + 1 + 2));
    assert(d2r_pl2_blend_row(&q, 60, 1) == NULL);
    assert(d2r_pl2_blend_row(&q, 50, 256) == NULL);

    /* base palette (RGB0 in PL2!) */
    d2r_palette pal;
    assert(d2r_pl2_base_palette(&q, &pal) == D2R_PAL_OK);
    assert(d2r_rgba_r(pal.c[42]) == 42);
    assert(d2r_rgba_g(pal.c[42]) == 255 - 42);
    assert(d2r_rgba_b(pal.c[42]) == 21);
    assert(d2r_rgba_a(pal.c[42]) == 0xFF);

    /* text colors: 13 x 3 raw bytes after darken */
    assert(q.text_colors[0] == 10 && q.text_colors[38] == 42);

    /* Below both canonical layouts: truncated. */
    assert(d2r_pl2_parse(&q, buf, 442915) == D2R_PAL_ERR_TRUNCATED);
    assert(q.data == NULL && d2r_pl2_lut(&q, D2R_PL2_TONE_G, 0) == NULL);
    assert(d2r_pl2_base_palette(&q, &pal) == D2R_PAL_ERR_ARG);
    assert(d2r_pl2_parse(&q, buf, n) == D2R_PAL_OK);
    assert(d2r_pl2_parse(NULL, buf, n) == D2R_PAL_ERR_ARG);

    free(buf);
    puts("d2pal: .pl2 group map + accessors exact");
}

/* ------------------------------------------------------------------ *
 * 2b. .pl2 classic variant (12 text colors, 442,916 bytes)
 * ------------------------------------------------------------------ */
static void test_pl2_classic(void) {
    /* The classic layout shares every offset with LoD down to the darken
     * table; only the text-color block shrinks from 13 to 12 entries, so
     * the 12 shift LUTs start at 0x6B624 and end exactly at EOF:
     * 0x6B624 + 12*256 = 0x6C224 = 442,916. Hand-derived sizes. */
    size_t n = 442916;
    uint8_t *buf = (uint8_t *)calloc(1, n);
    assert(buf);

    /* base palette: entry i = (R=i, G=255-i, B=i/2, 0 pad) */
    for (uint32_t i = 0; i < 256; i++) {
        buf[i * 4 + 0] = (uint8_t)i;
        buf[i * 4 + 1] = (uint8_t)(255 - i);
        buf[i * 4 + 2] = (uint8_t)(i / 2);
        buf[i * 4 + 3] = 0;
    }
    /* markers in a couple of variant-independent groups */
    for (uint32_t o = 0; o < 256; o++) {
        buf[0x00400 + o] = (uint8_t)(o);              /* light level 0    */
        buf[0x5B500 + 9u * 256u + o] = (uint8_t)(o ^ 0x5B); /* max comp 9 */
        buf[0x6B500 + o] = (uint8_t)(o ^ 0xD5);       /* darken           */
    }
    /* 12 text colors at 0x6B600 (entry i = 10+i, 20+i, 30+i), then the
     * 12 shift LUTs at 0x6B624 (shift i byte o = i + o)                 */
    for (uint32_t i = 0; i < 12; i++) {
        buf[0x6B600 + i * 3 + 0] = (uint8_t)(10 + i);
        buf[0x6B600 + i * 3 + 1] = (uint8_t)(20 + i);
        buf[0x6B600 + i * 3 + 2] = (uint8_t)(30 + i);
        for (uint32_t o = 0; o < 256; o++)
            buf[0x6B624 + i * 256 + o] = (uint8_t)(i + o);
    }
    assert(0x6B624 + 12u * 256u == n); /* exact EOF landing */

    d2r_pl2 q;
    assert(d2r_pl2_parse(&q, buf, n) == D2R_PAL_OK);
    assert(q.text_shifts == buf + 0x6B624);
    assert(q.text_colors == buf + 0x6B600);
    /* shifts 0..11 readable with hand-derived marker content            */
    for (uint32_t i = 0; i < 12; i++) {
        const uint8_t *lut = d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, i);
        assert(lut != NULL);
        assert(lut[0] == (uint8_t)i && lut[255] == (uint8_t)(i + 255));
    }
    /* the 13th LoD index must fail the in-buffer bounds check           */
    assert(d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, 12) == NULL);
    assert(q.text_colors[0] == 10 && q.text_colors[35] == 41);
    /* variant-independent groups unchanged                              */
    assert(d2r_pl2_lut(&q, D2R_PL2_LIGHT_LEVEL, 0)[200] == 200);
    assert(d2r_pl2_lut(&q, D2R_PL2_LIGHT_LEVEL, 32) == NULL);
    assert(d2r_pl2_lut(&q, D2R_PL2_MAX_COMPONENT, 9)[9] == (uint8_t)(9 ^ 0x5B));
    assert(d2r_pl2_lut(&q, D2R_PL2_DARKEN, 0)[40] == (uint8_t)(40 ^ 0xD5));
    assert(d2r_pl2_blend_row(&q, 50, 7) == q.blend50 + 7u * 256u);
    d2r_palette pal;
    assert(d2r_pl2_base_palette(&q, &pal) == D2R_PAL_OK);
    assert(d2r_rgba_r(pal.c[42]) == 42 && d2r_rgba_b(pal.c[42]) == 21);

    /* Below classic is truncated; intermediate sizes are ambiguous. */
    assert(d2r_pl2_parse(&q, buf, n - 1) == D2R_PAL_ERR_TRUNCATED);
    assert(q.data == NULL);
    uint8_t *mid = (uint8_t *)calloc(1, 443174);
    assert(mid);
    assert(d2r_pl2_parse(&q, mid, 443174) == D2R_PAL_ERR_SIZE);
    assert(q.text_shifts == NULL);
    free(mid);
    /* the LoD map above D2R_PL2_SIZE - 1 is covered by test_pl2 */
    free(buf);
    puts("d2pal: .pl2 classic variant (12 text colors, shifts at 0x6B624)");
}

/* Independently authored tail, generated from counts rather than parser
 * offsets. In particular, modern-minus-one must never select classic. */
static void test_pl2_variant_policy(void) {
    const size_t prefix = 439808;
    uint8_t *buf = calloc(1, 443176);
    assert(buf);
    d2r_pl2 q, zero = {0};
    for (unsigned count = 12; count <= 13; count++) {
        size_t off = prefix + count * 3;
        size_t size = off + count * 256;
        for (unsigned i = 0; i < count; i++) {
            memset(buf + prefix + i * 3, 100 + i, 3);
            for (unsigned j = 0; j < 256; j++)
                buf[off + i * 256 + j] = (uint8_t)(i * 17 + j);
        }
        d2r_pl2_variant variant = count == 12 ? D2R_PL2_VARIANT_CLASSIC
                                             : D2R_PL2_VARIANT_MODERN;
        assert(d2r_pl2_parse_variant(&q, buf, size, variant) == D2R_PAL_OK);
        assert(d2r_pl2_parse(&q, buf, size) == D2R_PAL_OK);
        assert(q.text_shifts == buf + off);
        for (unsigned i = 0; i < count; i++) {
            const uint8_t *lut = d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, i);
            assert(lut);
            for (unsigned j = 0; j < 256; j++)
                assert(lut[j] == (uint8_t)(i * 17 + j));
        }
        assert(d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, count) == NULL);
        assert(d2r_pl2_parse_variant(&q, buf, size - 1, variant) == D2R_PAL_ERR_TRUNCATED);
        assert(memcmp(&q, &zero, sizeof q) == 0);
        assert(d2r_pl2_parse_variant(&q, buf, size + 1, variant) == D2R_PAL_ERR_SIZE);
    }
    for (size_t size = 442917; size < 443175; size++) {
        assert(d2r_pl2_parse(&q, buf, size) == D2R_PAL_ERR_SIZE);
        assert(memcmp(&q, &zero, sizeof q) == 0);
        assert(d2r_pl2_parse_variant(&q, buf, size, D2R_PL2_VARIANT_MODERN) == D2R_PAL_ERR_TRUNCATED);
    }
    /* Exact classic-size truncation is inherently ambiguous in AUTO;
     * provenance supplied as MODERN prevents that fallback. */
    assert(d2r_pl2_parse(&q, buf, 442916) == D2R_PAL_OK);
    assert(d2r_pl2_parse_variant(&q, buf, 442916, D2R_PL2_VARIANT_MODERN) == D2R_PAL_ERR_TRUNCATED);
    assert(d2r_pl2_parse_variant(&q, buf, 443175, D2R_PL2_VARIANT_CLASSIC) == D2R_PAL_ERR_SIZE);
    assert(d2r_pl2_parse(&q, buf, 443176) == D2R_PAL_ERR_SIZE);
    assert(d2r_pl2_parse_variant(&q, buf, 443175, (d2r_pl2_variant)99) == D2R_PAL_ERR_ARG);
    assert(memcmp(&q, &zero, sizeof q) == 0);
    assert(d2r_pl2_parse(&q, NULL, 443175) == D2R_PAL_ERR_ARG);
    assert(memcmp(&q, &zero, sizeof q) == 0);
    assert(strcmp(d2r_pal_errstr(D2R_PAL_ERR_SIZE), "unknown error") != 0);
    free(buf);
    puts("d2pal: strict sizes + explicit variants + authored truncation regression exact");
}

/* ------------------------------------------------------------------ *
 * 2c. Real classic-variant regression (shipped loading\Pal.PL2)
 * ------------------------------------------------------------------ */
static void test_pl2_real_classic(void) {
    const char *path = getenv("D2R_TEST_CLASSIC_PL2");
    static const char *cands[] = {
        "build/glm2-asset-sweep/files/d2data/data/global/palette/loading/Pal.PL2",
        "../../build/glm2-asset-sweep/files/d2data/data/global/palette/loading/Pal.PL2",
    };
    if (!path) {
        for (size_t i = 0; i < sizeof cands / sizeof cands[0]; i++) {
            FILE *f = fopen(cands[i], "rb");
            if (f) { fclose(f); path = cands[i]; break; }
        }
    }
    if (!path) {
        puts("d2pal: classic pl2 real-file regression: SKIP (file absent)");
        return;
    }
    uint8_t *bytes = NULL;
    size_t len = 0;
    d2r_pl2 q;
    assert(d2r_pl2_from_file(&q, path, &bytes, &len) == D2R_PAL_OK);
    assert(len == 442916);              /* exact classic size            */
    assert(q.text_shifts == bytes + 0x6B624);
    assert(d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, 11) != NULL);
    assert(d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, 12) == NULL);
    d2r_palette pal;
    assert(d2r_pl2_base_palette(&q, &pal) == D2R_PAL_OK);
    const uint8_t *row = d2r_pl2_blend_row(&q, 50, 1);
    assert(row != NULL && row[0] == bytes[0x13500 + 256u + 0u]);
    free(bytes);
    puts("d2pal: classic pl2 real-file regression OK (loading Pal.PL2)");
}

/* ------------------------------------------------------------------ *
 * 3. File loaders
 * ------------------------------------------------------------------ */
static void test_files(void) {
    /* build/ exists (created by the Makefile); gitignored scratch */
    const char *tmp = getenv("D2R_TEST_TMPDIR");
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/d2pal_test_scratch.bin",
                     tmp ? tmp : "build");
    assert(n > 0 && (size_t)n < sizeof path);

    uint8_t raw[768];
    for (uint32_t i = 0; i < 256; i++) {
        raw[i * 3 + 0] = (uint8_t)i;
        raw[i * 3 + 1] = (uint8_t)(i + 1);
        raw[i * 3 + 2] = (uint8_t)(i + 2);
    }
    FILE *f = fopen(path, "wb");
    assert(f);
    fwrite(raw, 1, sizeof raw, f);
    fclose(f);

    d2r_palette pal;
    assert(d2r_pal_from_dat_file(&pal, path) == D2R_PAL_OK);
    assert(d2r_rgba_r(pal.c[9]) == 11 && d2r_rgba_b(pal.c[9]) == 9);
    assert(d2r_pal_from_dat_file(&pal, "build/does_not_exist.dat") ==
           D2R_PAL_ERR_IO);

    /* whole-file slurp */
    uint8_t *bytes = NULL;
    size_t len = 0;
    assert(d2r_pal_read_file(path, &bytes, &len) == D2R_PAL_OK);
    assert(len == 768 && bytes[5] == raw[5]);
    free(bytes);

    /* A failed file parse must not leave pointers into the freed slurp. */
    d2r_pl2 q;
    memset(&q, 0xA5, sizeof q);
    assert(d2r_pl2_from_file(&q, path, &bytes, &len) == D2R_PAL_ERR_TRUNCATED);
    assert(bytes == NULL && len == 0 && q.data == NULL);
    assert(d2r_pl2_lut(&q, D2R_PL2_LIGHT_LEVEL, 0) == NULL);

    /* Ambiguous modern-minus-one size: same cleared failure contract. */
    f = fopen(path, "wb");
    assert(f);
    uint8_t *short_modern = calloc(1, D2R_PL2_SIZE - 1);
    assert(short_modern);
    assert(fwrite(short_modern, 1, D2R_PL2_SIZE - 1, f) == D2R_PL2_SIZE - 1);
    assert(fclose(f) == 0);
    free(short_modern);
    memset(&q, 0xA5, sizeof q);
    assert(d2r_pl2_from_file(&q, path, &bytes, &len) == D2R_PAL_ERR_SIZE);
    assert(bytes == NULL && len == 0 && q.data == NULL);
    assert(d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, 0) == NULL);

    remove(path);
    puts("d2pal: file loaders round-trip");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke
 * ------------------------------------------------------------------ */
static int smoke(int argc, char **argv) {
    if (argc < 2) return 0;
    d2r_palette pal;
    int rc = d2r_pal_from_dat_file(&pal, argv[1]);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[1], d2r_pal_errstr(rc));
        return 1;
    }
    printf("smoke pal %s:\n", argv[1]);
    for (int i = 0; i < 8; i++) {
        uint32_t c = pal.c[i];
        printf("  idx %3d: r=%3u g=%3u b=%3u\n", i, d2r_rgba_r(c),
               d2r_rgba_g(c), d2r_rgba_b(c));
    }
    /* average color (rough sanity: act palettes are brownish/dark) */
    uint32_t sr = 0, sg = 0, sb = 0;
    for (uint32_t i = 1; i < 256; i++) {
        sr += d2r_rgba_r(pal.c[i]);
        sg += d2r_rgba_g(pal.c[i]);
        sb += d2r_rgba_b(pal.c[i]);
    }
    printf("  mean (idx 1..255): r=%u g=%u b=%u\n", sr / 255, sg / 255,
           sb / 255);

    if (argc >= 3) {
        uint8_t *bytes = NULL;
        size_t len = 0;
        d2r_pl2 p;
        rc = d2r_pl2_from_file(&p, argv[2], &bytes, &len);
        if (rc != D2R_PAL_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[2], d2r_pal_errstr(rc));
            return 1;
        }
        printf("smoke pl2 %s: %zu bytes\n", argv[2], len);
        d2r_palette base;
        assert(d2r_pl2_base_palette(&p, &base) == D2R_PAL_OK);
        printf("  base[0]: r=%u g=%u b=%u | base[255]: r=%u g=%u b=%u\n",
               d2r_rgba_r(base.c[0]), d2r_rgba_g(base.c[0]),
               d2r_rgba_b(base.c[0]), d2r_rgba_r(base.c[255]),
               d2r_rgba_g(base.c[255]), d2r_rgba_b(base.c[255]));
        const uint8_t *row = d2r_pl2_blend_row(&p, 50, 0);
        printf("  blend50[0][0..7]:");
        for (int i = 0; i < 8; i++) printf(" %u", row[i]);
        printf("\n");
        const uint8_t *ll = d2r_pl2_lut(&p, D2R_PL2_LIGHT_LEVEL, 15);
        printf("  light15[0..7]:");
        for (int i = 0; i < 8; i++) printf(" %u", ll[i]);
        printf("\n");
        free(bytes);
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2) return smoke(argc, argv);
    test_dat();
    test_pl2();
    test_pl2_classic();
    test_pl2_variant_policy();
    test_pl2_real_classic();
    test_files();
    puts("runtime d2pal: PASS");
    return 0;
}
