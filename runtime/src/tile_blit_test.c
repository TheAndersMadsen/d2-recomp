/* Authored-fixture pixel-exact tests for the DT1 tile-block blit.
 * No game files/assets, no sibling raster modules: the link set is
 * tile_blit.c + this file (+ address_space.c via the fleet rule).
 *
 * Strategy: a small set of hand-derived exact expectations for clarity,
 * plus an INDEPENDENT two-stage reference model (materialize the block
 * into a cell canvas, mirror, clip-copy) swept across dozens of
 * placements so every pixel of every case is asserted.
 */
#include "d2r/tile_blit.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long t_checks;

#define CHECK(cond)                                                     \
    do {                                                                \
        t_checks++;                                                     \
        if (!(cond)) {                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,     \
                    #cond);                                             \
            exit(1);                                                    \
        }                                                               \
    } while (0)

#define GUARD 0xE7 /* leading/trailing canary bytes around the surface */

static int64_t t_abs(int64_t v) { return v < 0 ? -v : v; }

/* -- fixture helpers ------------------------------------------------ */

static d2r_dt1_block make_block(int16_t x, int16_t y, uint8_t gx, uint8_t gy,
                                int16_t format, const uint8_t *data,
                                uint32_t length) {
    d2r_dt1_block bl;
    memset(&bl, 0, sizeof bl);
    bl.x = x;
    bl.y = y;
    bl.grid_x = gx;
    bl.grid_y = gy;
    bl.format = format;
    bl.length = length;
    bl.data = data;
    return bl;
}

static d2r_surface make_surface(uint8_t *indices, uint32_t w, uint32_t h,
                                uint32_t pitch) {
    d2r_surface s;
    s.w = w;
    s.h = h;
    s.pitch = pitch;
    s.indices = indices;
    return s;
}

/* Raw allocation for a guarded surface: [GUARD][rows...][GUARD]. */
#define SURF_BUF(name, w_, h_, pitch_, fill_)                            \
    uint8_t name[1u + (size_t)((h_) - 1u) * (pitch_) + (w_) + 1u];       \
    memset(name, GUARD, sizeof name);                                    \
    memset(name + 1, (fill_), sizeof name - 2u)

/* -- independent reference model ------------------------------------ */

/* Format-fact scanline tables retyped for the reference (independent of
 * tile_blit.c's private copies). */
static const uint8_t r_xjump[15] = { 14, 12, 10, 8, 6, 4, 2, 0, 2, 4, 6,
                                     8, 10, 12, 14 };
static const uint8_t r_nbpix[15] = { 4, 8, 12, 16, 20, 24, 28, 32,
                                     28, 24, 20, 16, 12, 8, 4 };

#define REF_CELL_H 48 /* >= any well-formed fixture's row count */

/* Stage 1: materialize the block into its cell canvas (cw x REF_CELL_H,
 * index 0 pixels included — transparency is applied only at stage 2). */
static void ref_materialize(const d2r_dt1_block *bl, uint8_t *cell,
                            int32_t cw) {
    memset(cell, 0, (size_t)cw * REF_CELL_H);
    size_t idx = 0;
    if (bl->format == 1) {
        for (int row = 0; row < 15; row++) {
            for (uint32_t k = 0; k < r_nbpix[row]; k++, idx++) {
                int32_t c = (int32_t)r_xjump[row] + (int32_t)k;
                if (c < cw && row < REF_CELL_H)
                    cell[(size_t)row * (size_t)cw + (size_t)c] =
                        bl->data[idx];
            }
        }
        return;
    }
    int32_t x = 0, row = 0;
    idx = 0;
    while (idx < bl->length) {
        uint32_t skip = bl->data[idx];
        uint32_t run = bl->data[idx + 1];
        idx += 2;
        if (skip == 0 && run == 0) { x = 0; row++; continue; }
        x += (int32_t)skip;
        for (uint32_t k = 0; k < run; k++) {
            int32_t c = x + (int32_t)k;
            if (c >= 0 && c < cw && row >= 0 && row < REF_CELL_H)
                cell[(size_t)row * (size_t)cw + (size_t)c] =
                    bl->data[idx + k];
        }
        idx += run;
        x += (int32_t)run;
    }
}

/* Stage 2: mirror within the cell, then clip-copy onto the view whose
 * row 0 is `idx`. Returns the number of pixels written. */
static long ref_blit(uint8_t *idx, uint32_t w, uint32_t h, uint32_t pitch,
                     int32_t dx, int32_t dy, const d2r_dt1_block *bl,
                     int32_t y_offset, int flip) {
    uint8_t cell[32 * REF_CELL_H];
    int32_t cw = bl->grid_x ? (int32_t)bl->grid_x : 32;
    ref_materialize(bl, cell, cw);
    long written = 0;
    for (int32_t row = 0; row < REF_CELL_H; row++) {
        for (int32_t c = 0; c < cw; c++) {
            uint8_t v = cell[(size_t)row * (size_t)cw + (size_t)c];
            if (!v) continue;
            int64_t local = flip ? (int64_t)cw - 1 - c : (int64_t)c;
            int64_t fx = (int64_t)dx + bl->x + local;
            int64_t fy = (int64_t)dy + bl->y + y_offset + row;
            if (fx < 0 || fy < 0 ||
                fx >= (int64_t)w || fy >= (int64_t)h)
                continue;
            idx[(size_t)fy * pitch + (size_t)fx] = v;
            written++;
        }
    }
    return written;
}

/* -- shared fixture blocks ------------------------------------------ */

/* Three-row RLE block (well-formed, asymmetric values):
 *   row 0: cols 2..4 = 7,8,9   encoded (2,3)
 *   row 1: cols 0..1 = 5,6     encoded (0,2)
 *   row 2: col 5      = 4      encoded (5,1)
 */
static const uint8_t k_rle_data[] = {
    2, 3, 7, 8, 9,   0, 0,   0, 2, 5, 6,   0, 0,   5, 1, 4
};

static d2r_dt1_block rle_fixture(void) {
    return make_block(1, 2, 32, 32, 0, k_rle_data,
                      (uint32_t)sizeof k_rle_data);
}

/* 256-byte isometric diamond; every byte distinct and nonzero. */
static uint8_t k_iso_data[D2R_DT1_ISO_BYTES];

static void iso_fixture_init(void) {
    for (size_t i = 0; i < sizeof k_iso_data; i++)
        k_iso_data[i] = (uint8_t)((i * 37u + 11u) % 255u + 1u);
}

static d2r_dt1_block iso_fixture(void) {
    return make_block(0, 0, 32, 32, 1, k_iso_data, D2R_DT1_ISO_BYTES);
}

static long sum_nbpix(void) {
    long s = 0;
    for (int r = 0; r < 15; r++) s += r_nbpix[r];
    return s;
}

/* -- tests ----------------------------------------------------------- */

/* Hand-derived exact expectation for the RLE fixture on an 8x6 surface
 * at (1,1): six pixels, asserted against a fully explicit buffer. */
static void test_rle_exact_placement(void) {
    d2r_dt1_block bl = rle_fixture();
    SURF_BUF(raw, 8, 6, 10, 0x11);
    d2r_surface s = make_surface(raw + 1, 8, 6, 10);

    long rc = d2r_tile_blit(&s, sizeof(raw) - 2, 1, 1, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR);
    CHECK(rc == 6);

    /* Explicit expected buffer: block origin (1+1, 1+2) = (2,3).
     * row 0 -> surface row 3: (2+2,3)=(4,3)=7 (5,3)=8 (6,3)=9
     * row 1 -> surface row 4: (2+0,4)=(2,4)=5 (3,4)=6
     * row 2 -> surface row 5: (2+5,5)=(7,5)=4                        */
    uint8_t exp[sizeof raw];
    memset(exp, GUARD, sizeof exp);
    memset(exp + 1, 0x11, sizeof exp - 2);
    uint8_t *e = exp + 1;
    e[3 * 10 + 4] = 7;
    e[3 * 10 + 5] = 8;
    e[3 * 10 + 6] = 9;
    e[4 * 10 + 2] = 5;
    e[4 * 10 + 3] = 6;
    e[5 * 10 + 7] = 4;
    CHECK(memcmp(raw, exp, sizeof raw) == 0);
    /* Every destination pixel asserted individually (incl. guards). */
    for (size_t i = 0; i < sizeof raw; i++) CHECK(raw[i] == exp[i]);

    /* y_offset shifts the whole block up by one fixture row. */
    SURF_BUF(raw2, 8, 6, 10, 0x11);
    d2r_surface s2 = make_surface(raw2 + 1, 8, 6, 10);
    rc = d2r_tile_blit(&s2, sizeof(raw2) - 2, 1, 1, &bl, -1, 0,
                       D2R_DT1_ORIENT_FLOOR);
    CHECK(rc == 6);
    uint8_t *e2 = raw2 + 1;
    CHECK(e2[2 * 10 + 4] == 7 && e2[2 * 10 + 5] == 8 &&
          e2[2 * 10 + 6] == 9);
    CHECK(e2[3 * 10 + 2] == 5 && e2[3 * 10 + 3] == 6);
    CHECK(e2[4 * 10 + 7] == 4);
    CHECK(e2[3 * 10 + 4] == 0x11 && e2[5 * 10 + 7] == 0x11);
}

static void test_transparency(void) {
    /* Index 0 is never written; the destination keeps its prior byte. */
    const uint8_t data[] = { 0, 4, 1, 0, 2, 0,   0, 0,   0, 2, 0, 3 };
    d2r_dt1_block bl = make_block(0, 0, 32, 32, 0, data,
                                  (uint32_t)sizeof data);
    SURF_BUF(raw, 6, 4, 8, 0x5A);
    d2r_surface s = make_surface(raw + 1, 6, 4, 8);

    long rc = d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR);
    CHECK(rc == 3);
    uint8_t *e = raw + 1;
    CHECK(e[0] == 1 && e[1] == 0x5A && e[2] == 2 && e[3] == 0x5A);
    CHECK(e[8 + 1] == 3);
    for (size_t i = 0; i < sizeof raw; i++) {
        if (i == 1 + 0 || i == 1 + 2 || i == 1 + 8 + 1) continue;
        CHECK(raw[i] == (i == 0 || i == sizeof raw - 1 ? GUARD : 0x5A));
    }

    /* Layering: a second tile punches through exactly where the first
     * tile was transparent (index 0) and nowhere else. */
    SURF_BUF(raw2, 6, 4, 8, 0x5A);
    d2r_surface s2 = make_surface(raw2 + 1, 6, 4, 8);
    CHECK(d2r_tile_blit(&s2, sizeof(raw2) - 2, 0, 0, &bl, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == 3);
    const uint8_t under[] = { 0, 2, 1, 9, 0, 0, 0, 2, 0, 8 };
    d2r_dt1_block b2 = make_block(0, 0, 32, 32, 0, under,
                                  (uint32_t)sizeof under);
    CHECK(d2r_tile_blit(&s2, sizeof(raw2) - 2, 0, 0, &b2, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == 3);
    uint8_t *f = raw2 + 1;
    CHECK(f[0] == 1 && f[1] == 9 && f[2] == 2 && f[3] == 0x5A);
    CHECK(f[8 + 0] == 0x5A && f[8 + 1] == 8);
}

static void test_flip_rle(void) {
    d2r_dt1_block bl = rle_fixture();

    /* Hand case on a 40-wide surface, block origin (2+1, 3+2) = (3,5):
     * flip mirrors local col L to 31-L inside the 32-wide cell. */
    SURF_BUF(ra, 40, 8, 44, 0x21);
    d2r_surface sa = make_surface(ra + 1, 40, 8, 44);
    SURF_BUF(rb, 40, 8, 44, 0x21);
    d2r_surface sb = make_surface(rb + 1, 40, 8, 44);
    CHECK(d2r_tile_blit(&sa, sizeof(ra) - 2, 2, 3, &bl, 0, 0,
                        D2R_DT1_ORIENT_LEFT_WALL) == 6);
    CHECK(d2r_tile_blit(&sb, sizeof(rb) - 2, 2, 3, &bl, 0, 1,
                        D2R_DT1_ORIENT_LEFT_WALL) == 6);

    uint8_t *a = ra + 1, *b = rb + 1;
    /* row 5 (= dst_y 3 + block y 2): local 2,3,4 = 7,8,9 ->
     * mirrored 29,28,27 (+bx 3) -> 32,31,30 */
    CHECK(a[5 * 44 + 5] == 7 && b[5 * 44 + 32] == 7);
    CHECK(a[5 * 44 + 6] == 8 && b[5 * 44 + 31] == 8);
    CHECK(a[5 * 44 + 7] == 9 && b[5 * 44 + 30] == 9);
    /* row 6: local 0,1 = 5,6 -> normal x 3,4; mirrored 31,30 (+3) -> 34,33 */
    CHECK(a[6 * 44 + 3] == 5 && b[6 * 44 + 34] == 5);
    CHECK(a[6 * 44 + 4] == 6 && b[6 * 44 + 33] == 6);
    /* row 7: local 5 = 4 -> normal x 8; mirrored 26 (+3) -> 29 */
    CHECK(a[7 * 44 + 8] == 4 && b[7 * 44 + 29] == 4);
    /* the normal blit's cells stay pristine under the flip */
    CHECK(b[5 * 44 + 5] == 0x21 && b[6 * 44 + 3] == 0x21 &&
          b[7 * 44 + 8] == 0x21);

    /* Full-buffer reference agreement across placements, both flips. */
    const int32_t xs[] = { -40, -33, -1, 0, 1, 8, 39, 40, 47, INT32_MAX };
    const int32_t ys[] = { -12, -6, -1, 0, 1, 4, 7, 8, 15, INT32_MIN };
    for (size_t i = 0; i < sizeof xs / sizeof xs[0]; i++) {
        for (size_t j = 0; j < sizeof ys / sizeof ys[0]; j++) {
            for (int flip = 0; flip <= 1; flip++) {
                SURF_BUF(g1, 40, 8, 44, 0x21);
                d2r_surface s1 = make_surface(g1 + 1, 40, 8, 44);
                SURF_BUF(g2, 40, 8, 44, 0x21);
                long r1 = d2r_tile_blit(&s1, sizeof(g1) - 2, xs[i],
                                        ys[j], &bl, 0, flip,
                                        D2R_DT1_ORIENT_LEFT_WALL);
                long r2 = ref_blit(g2 + 1, 40, 8, 44, xs[i], ys[j], &bl,
                                   0, flip);
                CHECK(r1 == r2);
                CHECK(memcmp(g1, g2, sizeof g1) == 0);
                if (xs[i] == 1 && ys[j] == 1 && !flip) CHECK(r1 == 6);
            }
        }
    }
}

static void test_iso_diamond(void) {
    d2r_dt1_block bl = iso_fixture();
    SURF_BUF(raw, 32, 16, 36, 0x77);
    d2r_surface s = make_surface(raw + 1, 32, 16, 36);

    long rc = d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR);
    CHECK(rc == 256);
    CHECK(rc == sum_nbpix());

    /* Every diamond pixel asserted against the format-fact tables. */
    uint8_t *e = raw + 1;
    size_t idx = 0;
    for (int row = 0; row < 15; row++) {
        for (uint32_t k = 0; k < r_nbpix[row]; k++, idx++) {
            uint32_t c = r_xjump[row] + k;
            CHECK(e[(size_t)row * 36 + c] == k_iso_data[idx]);
        }
        for (uint32_t c = 0; c < 32; c++) { /* rest of the row pristine */
            if (c >= r_xjump[row] && c < r_xjump[row] + r_nbpix[row])
                continue;
            CHECK(e[(size_t)row * 36 + c] == 0x77);
        }
    }
    CHECK(e[15 * 36] == 0x77); /* row 15 untouched */

    /* Flip: the diamond is x-centered in its 32-wide cell, so positions
     * map onto themselves while values reverse within each row. */
    SURF_BUF(rf, 32, 16, 36, 0x77);
    d2r_surface sf = make_surface(rf + 1, 32, 16, 36);
    rc = d2r_tile_blit(&sf, sizeof(rf) - 2, 0, 0, &bl, 0, 1,
                       D2R_DT1_ORIENT_FLOOR);
    CHECK(rc == 256);
    uint8_t *f = rf + 1;
    idx = 0;
    for (int row = 0; row < 15; row++) {
        for (uint32_t k = 0; k < r_nbpix[row]; k++, idx++) {
            uint32_t mirrored = 31u - (r_xjump[row] + k);
            CHECK(f[(size_t)row * 36 + mirrored] == k_iso_data[idx]);
        }
    }
    CHECK(memcmp(raw, rf, sizeof raw) != 0); /* values really moved */

    /* Reference agreement across placements (normal + flipped). */
    const int32_t xs[] = { -36, -16, -1, 0, 3, 16, 31, 32, 47, INT32_MAX };
    const int32_t ys[] = { -20, -15, -1, 0, 2, 7, 15, 16, 30, INT32_MIN };
    for (size_t i = 0; i < sizeof xs / sizeof xs[0]; i++) {
        for (size_t j = 0; j < sizeof ys / sizeof ys[0]; j++) {
            for (int flip = 0; flip <= 1; flip++) {
                SURF_BUF(g1, 32, 16, 36, 0x77);
                d2r_surface s1 = make_surface(g1 + 1, 32, 16, 36);
                SURF_BUF(g2, 32, 16, 36, 0x77);
                long r1 = d2r_tile_blit(&s1, sizeof(g1) - 2, xs[i],
                                        ys[j], &bl, 0, flip,
                                        D2R_DT1_ORIENT_FLOOR);
                long r2 = ref_blit(g2 + 1, 32, 16, 36, xs[i], ys[j],
                                   &bl, 0, flip);
                CHECK(r1 == r2);
                CHECK(memcmp(g1, g2, sizeof g1) == 0);
                if (xs[i] == 0 && ys[j] == 0) CHECK(r1 == 256);
            }
        }
    }
}

static void test_orientation_contract(void) {
    d2r_dt1_block bl = iso_fixture();
    SURF_BUF(base, 32, 16, 36, 0x77);
    d2r_surface sb = make_surface(base + 1, 32, 16, 36);
    CHECK(d2r_tile_blit(&sb, sizeof(base) - 2, 0, 0, &bl, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == 256);

    /* Every documented orientation blits pixel-identically: geometry is
     * block->format's business, matching d2r_dt1_decode_tile. */
    const int32_t all[] = {
        D2R_DT1_ORIENT_FLOOR, D2R_DT1_ORIENT_LEFT_WALL,
        D2R_DT1_ORIENT_RIGHT_WALL, D2R_DT1_ORIENT_NCORNER_RIGHT,
        D2R_DT1_ORIENT_NCORNER_LEFT, D2R_DT1_ORIENT_LEFT_END,
        D2R_DT1_ORIENT_RIGHT_END, D2R_DT1_ORIENT_S_CORNER,
        D2R_DT1_ORIENT_LEFT_DOOR, D2R_DT1_ORIENT_RIGHT_DOOR,
        D2R_DT1_ORIENT_SPECIAL1, D2R_DT1_ORIENT_SPECIAL2,
        D2R_DT1_ORIENT_PILLAR, D2R_DT1_ORIENT_SHADOW,
        D2R_DT1_ORIENT_TREE, D2R_DT1_ORIENT_ROOF,
        D2R_DT1_ORIENT_LOWER_LEFT, D2R_DT1_ORIENT_LOWER_RIGHT,
        D2R_DT1_ORIENT_LOWER_NCORNER, D2R_DT1_ORIENT_LOWER_S_CORNER
    };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        SURF_BUF(g, 32, 16, 36, 0x77);
        d2r_surface s = make_surface(g + 1, 32, 16, 36);
        CHECK(d2r_tile_blit(&s, sizeof(g) - 2, 0, 0, &bl, 0, 0,
                            all[i]) == 256);
        CHECK(memcmp(g, base, sizeof g) == 0);
    }

    /* Outside the documented 0..19 set -> argument error, no writes. */
    const int32_t bad[] = { -1, 20, 100, INT32_MIN, INT32_MAX };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        SURF_BUF(g, 32, 16, 36, 0x77);
        d2r_surface s = make_surface(g + 1, 32, 16, 36);
        long rc = d2r_tile_blit(&s, sizeof(g) - 2, 0, 0, &bl, 0, 0,
                                bad[i]);
        CHECK(rc == -D2R_TILE_BLIT_ERR_ARG);
        uint8_t exp[sizeof g];
        memset(exp, GUARD, sizeof exp);
        memset(exp + 1, 0x77, sizeof exp - 2);
        CHECK(memcmp(g, exp, sizeof g) == 0);
    }
}

static void test_edge_clipping_named(void) {
    /* One named case per edge: the fixture's left column, top rows,
     * right column and bottom rows clipped in turn, each verified
     * against the reference. */
    d2r_dt1_block bl = rle_fixture();
    const struct { int32_t dx, dy; } edges[] = {
        { -2, 0 },  /* left: local 0 of row 1 clipped               */
        { 0, -4 },  /* top: fixture rows 0-1 clipped                */
        { 3, 0 },   /* right: local >= 4 clipped on the 8-wide surf */
        { 0, 5 },   /* bottom: every fixture row below the surface  */
        { -2, -4 }, /* two edges at once                            */
    };
    for (size_t i = 0; i < sizeof edges / sizeof edges[0]; i++) {
        SURF_BUF(g1, 8, 6, 10, 0x11);
        d2r_surface s1 = make_surface(g1 + 1, 8, 6, 10);
        SURF_BUF(g2, 8, 6, 10, 0x11);
        long r1 = d2r_tile_blit(&s1, sizeof(g1) - 2, edges[i].dx,
                                edges[i].dy, &bl, 0, 0,
                                D2R_DT1_ORIENT_FLOOR);
        long r2 = ref_blit(g2 + 1, 8, 6, 10, edges[i].dx, edges[i].dy,
                           &bl, 0, 0);
        CHECK(r1 == r2);
        CHECK(memcmp(g1, g2, sizeof g1) == 0);
        CHECK(r1 < 6); /* something really was clipped */
    }
}

static void test_stride_variant(void) {
    d2r_dt1_block bl = iso_fixture();

    /* Surface API vs raw-stride API agree, padding untouched; one fixed
     * buffer, three logical pitches (rows just start closer together). */
    const uint32_t pitches[] = { 32, 36, 40 };
    for (size_t p = 0; p < sizeof pitches / sizeof pitches[0]; p++) {
        SURF_BUF(g1, 32, 16, 40, 0x77);
        d2r_surface s1 = make_surface(g1 + 1, 32, 16, pitches[p]);
        SURF_BUF(g2, 32, 16, 40, 0x77);
        long r1 = d2r_tile_blit(&s1, sizeof(g1) - 2, 0, 0, &bl, 0, 0,
                                D2R_DT1_ORIENT_FLOOR);
        long r2 = d2r_tile_blit_stride(g2 + 1, sizeof(g2) - 2, 32, 16,
                                       pitches[p], 0, 0, &bl, 0, 0);
        CHECK(r1 == 256 && r2 == r1);
        CHECK(memcmp(g1, g2, sizeof g1) == 0);
    }

    /* Negative placement + nonzero y_offset + flip through the stride. */
    SURF_BUF(g1, 32, 16, 40, 0x77);
    d2r_surface s1 = make_surface(g1 + 1, 32, 16, 40);
    SURF_BUF(g2, 32, 16, 40, 0x77);
    long r1 = d2r_tile_blit(&s1, sizeof(g1) - 2, -7, -9, &bl, 3, 1,
                            D2R_DT1_ORIENT_ROOF);
    long r2 = d2r_tile_blit_stride(g2 + 1, sizeof(g2) - 2, 32, 16, 40,
                                   -7, -9, &bl, 3, 1);
    CHECK(r1 == r2);
    CHECK(memcmp(g1, g2, sizeof g1) == 0);

    /* Argument/validation surface of the stride variant. */
    uint8_t tiny[4];
    CHECK(d2r_tile_blit_stride(NULL, 0, 4, 4, 4, 0, 0, &bl, 0, 0) ==
          -D2R_TILE_BLIT_ERR_ARG);
    CHECK(d2r_tile_blit_stride(tiny, sizeof tiny, 4, 4, 3, 0, 0, &bl,
                               0, 0) == -D2R_TILE_BLIT_ERR_PITCH);
    CHECK(d2r_tile_blit_stride(tiny, sizeof tiny, 4, 4, 4, 0, 0, &bl,
                               0, 0) == -D2R_TILE_BLIT_ERR_BOUNDS);
    CHECK(d2r_tile_blit_stride(tiny, sizeof tiny, 4, 4, 4, 0, 0, NULL,
                               0, 0) == -D2R_TILE_BLIT_ERR_ARG);
    CHECK(d2r_tile_blit_stride(NULL, 0, 0, 4, 4, 0, 0, &bl, 0, 0) ==
          D2R_TILE_BLIT_OK); /* empty -> success, no writes */

    /* Argument checks precede the empty-surface early-out: a block that
     * claims pixels without data is an error even when nothing can be
     * written; a valid block on an empty surface succeeds with 0. */
    SURF_BUF(g3, 4, 4, 6, 0x11);
    d2r_surface s3 = make_surface(g3 + 1, 0, 4, 6);
    d2r_dt1_block broken = make_block(0, 0, 32, 32, 1, NULL, 10);
    CHECK(d2r_tile_blit(&s3, sizeof(g3) - 2, 0, 0, &broken, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == -D2R_TILE_BLIT_ERR_ARG);
    CHECK(d2r_tile_blit(&s3, sizeof(g3) - 2, 0, 0, &bl, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == D2R_TILE_BLIT_OK);
}

static void test_surface_validation(void) {
    d2r_dt1_block bl = rle_fixture();
    SURF_BUF(raw, 8, 6, 10, 0x11);
    d2r_surface good = make_surface(raw + 1, 8, 6, 10);
    d2r_surface s;

    CHECK(d2r_tile_blit(NULL, 0, 0, 0, &bl, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == -D2R_TILE_BLIT_ERR_ARG);
    CHECK(d2r_tile_blit(&good, sizeof(raw) - 2, 0, 0, NULL, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == -D2R_TILE_BLIT_ERR_ARG);

    s = good;
    s.pitch = 7; /* < w */
    CHECK(d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &bl, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == -D2R_TILE_BLIT_ERR_PITCH);

    s = good;
    s.indices = NULL; /* nonempty surface without memory */
    CHECK(d2r_tile_blit(&s, 0, 0, 0, &bl, 0, 0, D2R_DT1_ORIENT_FLOOR) ==
          -D2R_TILE_BLIT_ERR_ARG);

    s = good;
    CHECK(d2r_tile_blit(&s, (size_t)(6 - 1) * 10 + 8 - 1, 0, 0, &bl, 0,
                        0, D2R_DT1_ORIENT_FLOOR) ==
          -D2R_TILE_BLIT_ERR_BOUNDS);

    /* Overflow before bounds: the span cannot be addressed at all. */
    s = good;
    s.w = 1;
    s.h = UINT32_MAX;
    s.pitch = UINT32_MAX;
    CHECK(d2r_tile_blit(&s, SIZE_MAX, 0, 0, &bl, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) ==
          -D2R_TILE_BLIT_ERR_OVERFLOW);

    /* Block claiming pixels without data. */
    d2r_dt1_block nodata = make_block(0, 0, 32, 32, 0, NULL, 4);
    s = good;
    CHECK(d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &nodata, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == -D2R_TILE_BLIT_ERR_ARG);

    /* Zero-length block: valid, writes nothing. */
    d2r_dt1_block empty = make_block(0, 0, 32, 32, 0, NULL, 0);
    uint8_t exp[sizeof raw];
    memcpy(exp, raw, sizeof raw);
    CHECK(d2r_tile_blit(&good, sizeof(raw) - 2, 0, 0, &empty, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == 0);
    CHECK(memcmp(raw, exp, sizeof raw) == 0);

    /* Surface API on an empty (w==0,h==0) surface: arg checks still
     * apply (nodata errors), a valid block succeeds with 0 writes. */
    s = good;
    s.w = 0;
    s.h = 0;
    CHECK(d2r_tile_blit(&s, 0, 0, 0, &nodata, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == -D2R_TILE_BLIT_ERR_ARG);
    CHECK(d2r_tile_blit(&s, 0, 0, 0, &empty, 0, 0,
                        D2R_DT1_ORIENT_FLOOR) == D2R_TILE_BLIT_OK);
}

static void test_malformed_blocks(void) {
    SURF_BUF(raw, 32, 40, 36, 0x31);
    d2r_surface s = make_surface(raw + 1, 32, 40, 36);

    /* Truncated pair (odd tail byte). */
    {
        const uint8_t d[] = { 0, 2, 9, 9, 3 };
        d2r_dt1_block bl = make_block(0, 0, 32, 32, 0, d,
                                      (uint32_t)sizeof d);
        CHECK(d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR) ==
              -D2R_TILE_BLIT_ERR_FORMAT);
    }
    /* Run longer than the remaining stream. */
    {
        const uint8_t d[] = { 0, 4, 9, 9 };
        d2r_dt1_block bl = make_block(0, 0, 32, 32, 0, d,
                                      (uint32_t)sizeof d);
        CHECK(d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR) ==
              -D2R_TILE_BLIT_ERR_FORMAT);
    }
    /* Isometric block shorter than the fixed 256 pixels. */
    {
        const uint8_t d[255] = { 1 };
        d2r_dt1_block bl = make_block(0, 0, 32, 32, 1, d, sizeof d);
        CHECK(d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR) ==
              -D2R_TILE_BLIT_ERR_FORMAT);
    }
    {
        const uint8_t d[4] = { 0 };
        d2r_dt1_block bl = make_block(0, 0, 32, 32, 1, d, 0);
        CHECK(d2r_tile_blit(&s, sizeof(raw) - 2, 0, 0, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR) ==
              -D2R_TILE_BLIT_ERR_FORMAT);
    }
    /* Malformed input degrades deterministically. */
    {
        const uint8_t d[] = { 0, 4, 9, 9 };
        d2r_dt1_block bl = make_block(0, 0, 32, 32, 0, d,
                                      (uint32_t)sizeof d);
        SURF_BUF(a, 32, 40, 36, 0x31);
        d2r_surface sa = make_surface(a + 1, 32, 40, 36);
        SURF_BUF(b, 32, 40, 36, 0x31);
        d2r_surface sb = make_surface(b + 1, 32, 40, 36);
        long ra = d2r_tile_blit(&sa, sizeof(a) - 2, 0, 0, &bl, 0, 0,
                                D2R_DT1_ORIENT_FLOOR);
        long rb = d2r_tile_blit(&sb, sizeof(b) - 2, 0, 0, &bl, 0, 0,
                                D2R_DT1_ORIENT_FLOOR);
        CHECK(ra == rb && ra < 0);
        CHECK(memcmp(a, b, sizeof a) == 0);
    }
}

/* Authored three-block "wall" tile: two 32x32 RLE cells at y=-32/0 on
 * the left column plus one at (32,0) — blocks hang above the origin. */
static void make_wall_tile(d2r_dt1_tile *tile, uint8_t (*storage)[3][24]) {
    static const uint8_t a[] = { 0, 2, 1, 2, 0, 0, 0, 1, 3, 0, 0, 0, 0 };
    static const uint8_t b[] = { 0, 1, 4, 0, 0, 31, 1, 5, 0, 0 };
    static const uint8_t c[] = { 4, 2, 6, 7, 0, 0, 0, 1, 8 };
    memset(tile, 0, sizeof *tile);
    tile->orientation = D2R_DT1_ORIENT_LEFT_WALL;
    tile->width = 64;
    tile->height = -64;
    tile->block_count = 3;

    uint8_t(*s)[24] = storage[0];
    memcpy(s[0], a, sizeof a);
    memcpy(s[1], b, sizeof b);
    memcpy(s[2], c, sizeof c);
    tile->blocks = malloc(3 * sizeof *tile->blocks);
    if (!tile->blocks) exit(1);
    tile->blocks[0] = make_block(0, -32, 32, 32, 0, s[0],
                                 (uint32_t)sizeof a);
    tile->blocks[1] = make_block(0, 0, 32, 32, 0, s[1],
                                 (uint32_t)sizeof b);
    tile->blocks[2] = make_block(32, 0, 32, 32, 0, s[2],
                                 (uint32_t)sizeof c);
}

static void test_tile_blit_multi_block(void) {
    d2r_dt1_tile tile;
    uint8_t(*storage)[3][24] = malloc(sizeof *storage);
    if (!storage) exit(1);
    make_wall_tile(&tile, storage);

    SURF_BUF(g1, 64, 48, 70, 0x40);
    d2r_surface s1 = make_surface(g1 + 1, 64, 48, 70);
    SURF_BUF(g2, 64, 48, 70, 0x40);
    d2r_surface s2 = make_surface(g2 + 1, 64, 48, 70);

    long r1 = d2r_tile_blit_tile(&s1, sizeof(g1) - 2, 0, 0, &tile, 0);

    /* Manual equivalent: per-block blits with the extent shift -(-32). */
    long r2 = 0;
    r2 += d2r_tile_blit(&s2, sizeof(g2) - 2, 0, 0, &tile.blocks[0], 32,
                        0, D2R_DT1_ORIENT_LEFT_WALL);
    r2 += d2r_tile_blit(&s2, sizeof(g2) - 2, 0, 0, &tile.blocks[1], 32,
                        0, D2R_DT1_ORIENT_LEFT_WALL);
    r2 += d2r_tile_blit(&s2, sizeof(g2) - 2, 0, 0, &tile.blocks[2], 32,
                        0, D2R_DT1_ORIENT_LEFT_WALL);
    CHECK(r1 == r2 && r1 == 8);
    CHECK(memcmp(g1, g2, sizeof g1) == 0);

    /* Explicit pixel spot checks: the extent shift lands the hanging
     * block on rows 0.. and the origin block on rows 32+. */
    uint8_t *e = g1 + 1;
    CHECK(e[0 * 70 + 0] == 1 && e[0 * 70 + 1] == 2);     /* A row 0    */
    CHECK(e[1 * 70 + 0] == 3);                           /* A row 1    */
    CHECK(e[32 * 70 + 0] == 4);                          /* B row 0    */
    CHECK(e[33 * 70 + 31] == 5);                         /* B row 1    */
    CHECK(e[32 * 70 + 36] == 6 && e[32 * 70 + 37] == 7); /* C row 0    */
    CHECK(e[33 * 70 + 32] == 8);                         /* C row 1    */
    for (size_t i = 0; i < sizeof g1; i++) CHECK(g1[i] == g2[i]);

    /* Flip composes per tile too (mirror within each 32-wide cell). */
    SURF_BUF(g3, 64, 48, 70, 0x40);
    d2r_surface s3 = make_surface(g3 + 1, 64, 48, 70);
    CHECK(d2r_tile_blit_tile(&s3, sizeof(g3) - 2, 0, 0, &tile, 1) == 8);
    uint8_t *f = g3 + 1;
    CHECK(f[0 * 70 + 31] == 1 && f[0 * 70 + 30] == 2);
    CHECK(f[1 * 70 + 31] == 3);
    CHECK(f[32 * 70 + 31] == 4);
    CHECK(f[32 * 70 + 59] == 6 && f[32 * 70 + 58] == 7);
    CHECK(f[33 * 70 + 63] == 8);

    /* Tile-level argument contract. */
    CHECK(d2r_tile_blit_tile(NULL, 0, 0, 0, &tile, 0) ==
          -D2R_TILE_BLIT_ERR_ARG);
    tile.orientation = 99;
    CHECK(d2r_tile_blit_tile(&s1, sizeof(g1) - 2, 0, 0, &tile, 0) ==
          -D2R_TILE_BLIT_ERR_ARG);
    tile.orientation = D2R_DT1_ORIENT_LEFT_WALL;
    {
        d2r_dt1_tile notile;
        memset(&notile, 0, sizeof notile);
        notile.orientation = D2R_DT1_ORIENT_FLOOR;
        SURF_BUF(g4, 64, 48, 70, 0x40);
        d2r_surface s4 = make_surface(g4 + 1, 64, 48, 70);
        CHECK(d2r_tile_blit_tile(&s4, sizeof(g4) - 2, 0, 0, &notile,
                                 0) == 0);
        for (size_t i = 0; i < sizeof g4; i++)
            CHECK(g4[i] == (i == 0 || i == sizeof g4 - 1 ? GUARD : 0x40));
    }
    {
        d2r_dt1_tile broken;
        memset(&broken, 0, sizeof broken);
        broken.orientation = D2R_DT1_ORIENT_FLOOR;
        broken.block_count = 2;
        broken.blocks = NULL;
        CHECK(d2r_tile_blit_tile(&s1, sizeof(g1) - 2, 0, 0, &broken,
                                 0) == -D2R_TILE_BLIT_ERR_ARG);
    }

    /* All-positive block ys: the extent scan seeds at the FIRST block's
     * y (matching d2r_dt1_tile_block_extent), so the tile still shifts
     * up by -min_y = -16 — this exact shape came from a real DT1. */
    {
        static const uint8_t p0[] = { 0, 1, 9, 0, 0 };
        static const uint8_t p1[] = { 2, 1, 8, 0, 0 };
        d2r_dt1_tile pos;
        memset(&pos, 0, sizeof pos);
        pos.orientation = D2R_DT1_ORIENT_LEFT_END;
        pos.block_count = 2;
        pos.blocks = malloc(2 * sizeof *pos.blocks);
        if (!pos.blocks) exit(1);
        pos.blocks[0] = make_block(0, 16, 32, 32, 0, p0, (uint32_t)sizeof p0);
        pos.blocks[1] = make_block(32, 16, 32, 32, 0, p1, (uint32_t)sizeof p1);
        SURF_BUF(g5, 64, 48, 70, 0x40);
        d2r_surface s5 = make_surface(g5 + 1, 64, 48, 70);
        SURF_BUF(g6, 64, 48, 70, 0x40);
        d2r_surface s6 = make_surface(g6 + 1, 64, 48, 70);
        long r5 = d2r_tile_blit_tile(&s5, sizeof(g5) - 2, 0, 0, &pos, 0);
        long r6 = d2r_tile_blit(&s6, sizeof(g6) - 2, 0, 0, &pos.blocks[0],
                                -16, 0, D2R_DT1_ORIENT_LEFT_END) +
                  d2r_tile_blit(&s6, sizeof(g6) - 2, 0, 0, &pos.blocks[1],
                                -16, 0, D2R_DT1_ORIENT_LEFT_END);
        CHECK(r5 == 2 && r6 == 2);
        CHECK(memcmp(g5, g6, sizeof g5) == 0);
        uint8_t *p = g5 + 1;
        CHECK(p[0 * 70 + 0] == 9);   /* block y 16 - shift 16 -> row 0 */
        CHECK(p[0 * 70 + 34] == 8);  /* x 32 + local 2                  */
        free(pos.blocks);
    }

    free(tile.blocks);
    free(storage);
}

static void test_determinism(void) {
    d2r_dt1_block bl = iso_fixture();
    SURF_BUF(once, 32, 16, 36, 0x63);
    d2r_surface so = make_surface(once + 1, 32, 16, 36);
    SURF_BUF(twice, 32, 16, 36, 0x63);
    d2r_surface st = make_surface(twice + 1, 32, 16, 36);

    long a = d2r_tile_blit(&so, sizeof(once) - 2, 3, -2, &bl, 0, 1,
                           D2R_DT1_ORIENT_RIGHT_WALL);
    long b = d2r_tile_blit(&st, sizeof(twice) - 2, 3, -2, &bl, 0, 1,
                           D2R_DT1_ORIENT_RIGHT_WALL);
    long c = d2r_tile_blit(&st, sizeof(twice) - 2, 3, -2, &bl, 0, 1,
                           D2R_DT1_ORIENT_RIGHT_WALL);
    CHECK(a == b && b == c && a > 0);
    CHECK(memcmp(once, twice, sizeof once) == 0);

    /* RLE fixture, flipped and clipped, same story. */
    d2r_dt1_block rl = rle_fixture();
    SURF_BUF(r1, 8, 6, 10, 0x11);
    d2r_surface s1 = make_surface(r1 + 1, 8, 6, 10);
    SURF_BUF(r2, 8, 6, 10, 0x11);
    d2r_surface s2 = make_surface(r2 + 1, 8, 6, 10);
    a = d2r_tile_blit(&s1, sizeof(r1) - 2, -20, 30, &rl, 4, 1,
                      D2R_DT1_ORIENT_PILLAR);
    b = d2r_tile_blit(&s2, sizeof(r2) - 2, -20, 30, &rl, 4, 1,
                      D2R_DT1_ORIENT_PILLAR);
    c = d2r_tile_blit(&s2, sizeof(r2) - 2, -20, 30, &rl, 4, 1,
                      D2R_DT1_ORIENT_PILLAR);
    CHECK(a == b && b == c);
    CHECK(memcmp(r1, r2, sizeof r1) == 0);
}

/* Isometric composition smoke: a 2x2 cell diamond laid out with the
 * classic y-stagger (screen x = (j-i)*16, y = (i+j)*8). The four
 * diamonds must interlock without overwrites: every surface pixel is
 * written at most once and matches the fixture value the reference
 * composer derives from independent membership arithmetic. */
static void test_iso_composition(void) {
    d2r_dt1_block bl = iso_fixture();
    const uint32_t W = 64, H = 36, PITCH = 70;
    SURF_BUF(raw, W, H, PITCH, 0x80);
    d2r_surface s = make_surface(raw + 1, W, H, PITCH);

    struct { int32_t i, j; } cells[] = { { 0, 0 }, { 1, 0 }, { 0, 1 },
                                         { 1, 1 } };
    long total = 0;
    for (size_t n = 0; n < 4; n++) {
        int32_t sx = 16 * (cells[n].j - cells[n].i) + 16;
        int32_t sy = 8 * (cells[n].i + cells[n].j) + 2;
        long rc = d2r_tile_blit(&s, sizeof(raw) - 2, sx, sy, &bl, 0, 0,
                                D2R_DT1_ORIENT_FLOOR);
        CHECK(rc == 256);
        total += rc;
    }
    CHECK(total == 1024);

    /* Reference composer: independent membership + value arithmetic
     * (diamond test |2c-31| + 2*|2r-14| <= 32, inverted xjump/nbpix). */
    uint8_t expect[sizeof raw];
    memset(expect, GUARD, sizeof expect);
    memset(expect + 1, 0x80, sizeof expect - 2);
    int covered = 0;
    for (uint32_t py = 0; py < H; py++) {
        for (uint32_t px = 0; px < W; px++) {
            int owners = 0;
            uint8_t value = 0;
            for (size_t n = 0; n < 4; n++) {
                int64_t lx =
                    (int64_t)px - (16 * (cells[n].j - cells[n].i) + 16);
                int64_t ly = (int64_t)py -
                             (8 * (cells[n].i + cells[n].j) + 2);
                if (ly < 0 || ly > 14) continue;
                if (t_abs(2 * lx - 31) + 2 * t_abs(2 * ly - 14) > 32)
                    continue;
                owners++;
                int row = (int)ly;
                int k = (int)lx - r_xjump[row];
                CHECK(k >= 0 && k < r_nbpix[row]);
                int base = 0;
                for (int r = 0; r < row; r++) base += r_nbpix[r];
                value = k_iso_data[base + k];
            }
            CHECK(owners <= 1); /* diamonds interlock, never overlap */
            if (owners) {
                expect[1 + (size_t)py * PITCH + px] = value;
                covered++;
            }
        }
    }
    CHECK(covered == 1024);
    CHECK(memcmp(raw, expect, sizeof raw) == 0);
    for (size_t i = 0; i < sizeof raw; i++) CHECK(raw[i] == expect[i]);

    /* Named seam pixels: (0,0)'s apex and edges, the (1,1) apex, and a
     * pixel above it that must stay untouched. */
    uint8_t *e = raw + 1;
    CHECK(e[2 * 70 + 30] == k_iso_data[0]);   /* (0,0) apex          */
    CHECK(e[16 * 70 + 14] != 0x80);           /* (0,0) bottom edge   */
    CHECK(e[12 * 70 + 12] != 0x80);           /* (1,0) left edge     */
    CHECK(e[12 * 70 + 44] != 0x80);           /* (0,1) right edge    */
    CHECK(e[18 * 70 + 30] == k_iso_data[0]);  /* (1,1) apex          */
    CHECK(e[18 * 70 + 0] == 0x80);            /* off-diamond: no owner */

    /* Re-composing onto a fresh surface reproduces the same bytes, and
     * over-composing onto the composed surface is idempotent. */
    SURF_BUF(raw2, W, H, PITCH, 0x80);
    d2r_surface s2 = make_surface(raw2 + 1, W, H, PITCH);
    for (size_t n = 0; n < 4; n++) {
        int32_t sx = 16 * (cells[n].j - cells[n].i) + 16;
        int32_t sy = 8 * (cells[n].i + cells[n].j) + 2;
        CHECK(d2r_tile_blit(&s2, sizeof(raw2) - 2, sx, sy, &bl, 0, 0,
                            D2R_DT1_ORIENT_FLOOR) == 256);
    }
    CHECK(memcmp(raw2, raw, sizeof raw) == 0);
}

int main(void) {
    iso_fixture_init();
    test_rle_exact_placement();
    test_transparency();
    test_flip_rle();
    test_iso_diamond();
    test_orientation_contract();
    test_edge_clipping_named();
    test_stride_variant();
    test_surface_validation();
    test_malformed_blocks();
    test_tile_blit_multi_block();
    test_determinism();
    test_iso_composition();
    printf("runtime tile_blit: PASS (%ld checks; RLE/iso fixtures, flips, "
           "clipping sweeps, stride, determinism, 2x2 iso composition)\n",
           t_checks);
    return 0;
}
