/* unitcomp_test.c — path resolution + composite draw order (d2r/unitcomp.h).
 *
 *   1. paths: exact strings for the game's lookup names, including the
 *      player pattern (data\global\chars\BA\HD\BAHDLITNUHTH.dcc), the
 *      monster pattern and malformed-field rejections.
 *   2. compositing: two hand-built fake layers (4x4 pixel boxes, distinct
 *      palette indices, overlapping) whose COF priority table FLIPS the
 *      draw order between frames; the overlapping pixels prove the flip
 *      (frame 0: shield over weapon, frame 1: weapon over shield). Also:
 *      negative-coordinate union boxes, transparent-skip, blend rows when
 *      a layer overrides transparency, missing layers, empty composites,
 *      short frames and the oversize-canvas error.
 *   3. real-asset smoke (run with arguments; skipped by `make runtime`):
 *         build/unitcomp_test ASSET_ROOT OUT_DIR
 *      resolves COF + per-component DCC paths like the game, decodes
 *      directions 0 and 4 of BA (town-neutral + walk, light armor) and the
 *      fallen one (NU + WL), cross-checks frames-per-direction and speed
 *      against animdata.d2 and every DCC header, composites each frame in
 *      COF draw order and writes a PPM sprite strip per (unit, mode,
 *      direction) using the act1 palette.
 *
 * Link needs DEPS_unitcomp := runtime/src/cof.c runtime/src/dcc.c
 * runtime/src/d2pal.c runtime/src/animdata.c (cof parse, dcc decode,
 * palette/pl2 readers, animdata cross-check).
 */
#include "d2r/animdata.h"
#include "d2r/cof.h"
#include "d2r/d2pal.h"
#include "d2r/dcc.h"
#include "d2r/unitcomp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * 1. Path resolution
 * ------------------------------------------------------------------ */

static void expect_path(int rc, const char *got, const char *want,
                        const char *what) {
    if (rc != D2R_UC_OK || strcmp(got, want) != 0) {
        fprintf(stderr, "%s: got \"%s\" (%s), want \"%s\"\n", what, got,
                d2r_uc_errstr(rc), want);
        exit(1);
    }
}

static void test_paths(void) {
    char buf[512];

    int rc = d2r_uc_cof_path(buf, sizeof buf, D2R_UC_CHARS, "ba", "wl",
                             "hth");
    expect_path(rc, buf, "data\\global\\chars\\BA\\COF\\BAWLHTH.cof",
                "player cof");

    rc = d2r_uc_cof_path(buf, sizeof buf, D2R_UC_MONSTERS, "Fa", "nu",
                         "HTH");
    expect_path(rc, buf, "data\\global\\monsters\\FA\\COF\\FANUHTH.cof",
                "monster cof");

    rc = d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_HD,
                           "lit", "NU", "HTH", "dcc");
    expect_path(rc, buf, "data\\global\\chars\\BA\\HD\\BAHDLITNUHTH.dcc",
                "player layer (brief example)");

    rc = d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_TR,
                           "HVY", "A1", "1HS", "dc6");
    expect_path(rc, buf, "data\\global\\chars\\BA\\TR\\BATRHVYA11HS.dc6",
                "player layer, heavy, dc6");

    /* Monster weapon variants: AXE sits in the item-code slot. */
    rc = d2r_uc_layer_path(buf, sizeof buf, D2R_UC_MONSTERS, "fa",
                           D2R_COF_RH, "axe", "nu", "HTH", "dcc");
    expect_path(rc, buf,
                "data\\global\\monsters\\FA\\RH\\FARHAXENUHTH.dcc",
                "monster weapon variant");

    /* No item code at all. */
    rc = d2r_uc_layer_path(buf, sizeof buf, D2R_UC_MONSTERS, "fa",
                           D2R_COF_S1, "", "wl", "hth", "dcc");
    expect_path(rc, buf, "data\\global\\monsters\\FA\\S1\\FAS1WLHTH.dcc",
                "monster bare layer");

    /* The legal 4-letter weapon class fits. */
    rc = d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_RH,
                           "", "TH", "1HS", "dcc");
    expect_path(rc, buf, "data\\global\\chars\\BA\\RH\\BARHTH1HS.dcc",
                "4-letter weapon class");

    /* Malformed fields are rejected, not sanitized. */
    if (d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "B\\A", D2R_COF_HD,
                          "LIT", "WL", "HTH", "dcc") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "", D2R_COF_HD,
                          "LIT", "WL", "HTH", "dcc") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_HD,
                          "LIT", "W", "HTH", "dcc") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_HD,
                          "LIT", "WLK", "HTH", "dcc") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_HD,
                          "LIT", "WL", "", "dcc") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_HD,
                          "L T", "WL", "HTH", "dcc") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", 16, "LIT",
                          "WL", "HTH", "dcc") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_HD,
                          "LIT", "WL", "HTH", "") != D2R_UC_ERR_ARG ||
        d2r_uc_layer_path(buf, sizeof buf, D2R_UC_CHARS, "BA", D2R_COF_HD,
                          "LIT", "WL", "HTH", "html") != D2R_UC_ERR_ARG ||
        d2r_uc_cof_path(buf, sizeof buf, D2R_UC_CHARS, "BA", "WL", "") !=
            D2R_UC_ERR_ARG ||
        d2r_uc_cof_path(buf, 8, D2R_UC_CHARS, "BA", "WL", "HTH") !=
            D2R_UC_ERR_ARG ||
        d2r_uc_fs_path(buf, sizeof buf, NULL) != D2R_UC_ERR_ARG) {
        fprintf(stderr, "malformed path fields should fail\n");
        exit(1);
    }

    rc = d2r_uc_fs_path(buf, sizeof buf,
                        "data\\global\\chars\\BA\\HD\\BAHDLITNUHTH.dcc");
    expect_path(rc, buf, "data/global/chars/BA/HD/BAHDLITNUHTH.dcc",
                "fs path");

    puts("  unitcomp paths: exact");
}

/* ------------------------------------------------------------------ *
 * 2. Compositing with hand-built layers
 * ------------------------------------------------------------------ */

#define CA 0xAA /* weapon layer's color (component RH)                   */
#define CB 0xBB /* shield layer's color (component SH)                   */

/* Fabricate a d2r_dcc_dir with `nframes` frames of a box_w x box_h
 * constant-colored frame at box origin (min_x, min_y). */
static void make_dir(d2r_dcc_dir *dir, d2r_dcc_frame *frames,
                     uint8_t *storage, size_t storage_per_frame,
                     unsigned nframes, int32_t x, int32_t y, uint32_t w,
                     uint32_t h, uint8_t color) {
    memset(dir, 0, sizeof *dir);
    dir->frames_per_direction = nframes;
    dir->frames = frames;
    dir->min_x = x;
    dir->min_y = y;
    dir->width = w;
    dir->height = h;
    for (unsigned f = 0; f < nframes; f++) {
        memset(&frames[f], 0, sizeof frames[f]);
        frames[f].min_x = x;
        frames[f].min_y = y;
        frames[f].box_w = w;
        frames[f].box_h = h;
        frames[f].pixels = storage + f * storage_per_frame;
        memset(frames[f].pixels, color, storage_per_frame);
    }
}

/* Fabricate a 2-layer COF (RH + SH) whose draw order flips per frame in
 * direction 0 and does not in direction 1. */
static void make_cof(d2r_cof *cof, uint8_t *priority_storage) {
    memset(cof, 0, sizeof *cof);
    cof->layer_count = 2;
    cof->frames_per_dir = 2;
    cof->direction_count = 2;
    cof->layer[0].component = D2R_COF_RH;
    strcpy(cof->layer[0].weapon_class, "HTH");
    cof->layer[1].component = D2R_COF_SH;
    strcpy(cof->layer[1].weapon_class, "HTH");
    /* dir0: frame 0 = [RH bottom, SH top]; frame 1 = [SH bottom, RH top].
     * dir1: never flips. */
    priority_storage[0] = D2R_COF_RH;
    priority_storage[1] = D2R_COF_SH;
    priority_storage[2] = D2R_COF_SH;
    priority_storage[3] = D2R_COF_RH;
    priority_storage[4] = D2R_COF_RH;
    priority_storage[5] = D2R_COF_SH;
    priority_storage[6] = D2R_COF_RH;
    priority_storage[7] = D2R_COF_SH;
    cof->priority = priority_storage;
    cof->priority_len = 8;
}

static void test_compose_order_flip(void) {
    /* Layer RH: 4x4 at (0,0), color CA, 2 frames.
     * Layer SH: 4x4 at (2,2), color CB, 2 frames.
     * Union canvas: 6x6 at (0,0); the 2x2 overlap must swap owner. */
    static uint8_t rh_storage[2][16];
    static uint8_t sh_storage[2][16];
    static d2r_dcc_frame rh_frames[2], sh_frames[2];
    d2r_dcc_dir rh_dir, sh_dir;
    make_dir(&rh_dir, rh_frames, &rh_storage[0][0], 16, 2, 0, 0, 4, 4, CA);
    make_dir(&sh_dir, sh_frames, &sh_storage[0][0], 16, 2, 2, 2, 4, 4, CB);

    d2r_uc_layer layers[D2R_COF_COMPONENT_COUNT];
    memset(layers, 0, sizeof layers);
    layers[D2R_COF_RH].present = 1;
    layers[D2R_COF_RH].dir = &rh_dir;
    layers[D2R_COF_SH].present = 1;
    layers[D2R_COF_SH].dir = &sh_dir;

    d2r_cof cof;
    uint8_t prio[8];
    make_cof(&cof, prio);

    d2r_uc_frame out;
    memset(&out, 0, sizeof out);

    /* Direction 0, frame 0: SH drawn last -> SH owns the overlap. */
    int rc = d2r_uc_compose(&cof, 0, 0, layers, NULL, &out);
    if (rc != D2R_UC_OK) {
        fprintf(stderr, "compose d0f0 failed: %s\n", d2r_uc_errstr(rc));
        exit(1);
    }
    if (out.min_x != 0 || out.min_y != 0 || out.width != 6 ||
        out.height != 6 || out.pixels == NULL) {
        fprintf(stderr, "compose d0f0 geometry wrong: %d %d %u %u\n",
                out.min_x, out.min_y, out.width, out.height);
        exit(1);
    }
    /* RH spans (0..3, 0..3) with CA, SH spans (2..5, 2..5) with CB;
     * overlap is (2..3, 2..3). Corners outside both stay background. */
    if (out.pixels[0 * 6 + 0] != CA || /* RH-only top left            */
        out.pixels[1 * 6 + 1] != CA || /* RH-only near overlap        */
        out.pixels[5 * 6 + 5] != CB || /* SH-only bottom right        */
        out.pixels[2 * 6 + 2] != CB || /* overlap -> SH (drawn last)  */
        out.pixels[3 * 6 + 3] != CB || /* overlap -> SH               */
        out.pixels[0 * 6 + 5] != 0 ||  /* neither layer here          */
        out.pixels[5 * 6 + 0] != 0) {  /* neither layer here          */
        fprintf(stderr, "compose d0f0 pixel ownership wrong\n");
        exit(1);
    }
    d2r_uc_frame_free(&out);

    /* Direction 0, frame 1: the priority table flips -> RH on top. */
    rc = d2r_uc_compose(&cof, 0, 1, layers, NULL, &out);
    if (rc != D2R_UC_OK) {
        fprintf(stderr, "compose d0f1 failed: %s\n", d2r_uc_errstr(rc));
        exit(1);
    }
    if (out.pixels[2 * 6 + 2] != CA || out.pixels[3 * 6 + 3] != CA ||
        out.pixels[5 * 6 + 5] != CB || out.pixels[0] != CA) {
        fprintf(stderr, "compose d0f1 overlap not flipped to RH\n");
        exit(1);
    }
    d2r_uc_frame_free(&out);

    /* Direction 1, frame 1: no flip registered -> SH on top again. */
    rc = d2r_uc_compose(&cof, 1, 1, layers, NULL, &out);
    if (rc != D2R_UC_OK) {
        fprintf(stderr, "compose d1f1 failed: %s\n", d2r_uc_errstr(rc));
        exit(1);
    }
    if (out.pixels[2 * 6 + 2] != CB) {
        fprintf(stderr, "compose d1f1 should keep SH on top\n");
        exit(1);
    }
    d2r_uc_frame_free(&out);

    puts("  unitcomp compose order flip: exact");
}

static void test_compose_details(void) {
    /* Negative-coordinate boxes: RH at (-4,-4) 4x4, SH at (-2,-2) 4x4 ->
     * canvas 6x6 at (-4,-4) with overlap (2..3, 2..3). */
    static uint8_t rh_storage[16], sh_storage[16];
    static d2r_dcc_frame rh_frames[1], sh_frames[1];
    d2r_dcc_dir rh_dir, sh_dir;
    make_dir(&rh_dir, rh_frames, rh_storage, 16, 1, -4, -4, 4, 4, CA);
    make_dir(&sh_dir, sh_frames, sh_storage, 16, 1, -2, -2, 4, 4, CB);

    d2r_uc_layer layers[D2R_COF_COMPONENT_COUNT];
    memset(layers, 0, sizeof layers);
    layers[D2R_COF_RH].present = 1;
    layers[D2R_COF_RH].dir = &rh_dir;
    layers[D2R_COF_SH].present = 1;
    layers[D2R_COF_SH].dir = &sh_dir;

    d2r_cof cof;
    uint8_t prio[8];
    make_cof(&cof, prio);

    d2r_uc_frame out;
    memset(&out, 0, sizeof out);
    int rc = d2r_uc_compose(&cof, 0, 0, layers, NULL, &out);
    if (rc != D2R_UC_OK) {
        fprintf(stderr, "compose negative failed: %s\n", d2r_uc_errstr(rc));
        exit(1);
    }
    if (out.min_x != -4 || out.min_y != -4 || out.width != 6 ||
        out.height != 6) {
        fprintf(stderr, "negative union box wrong: %d %d %u %u\n",
                out.min_x, out.min_y, out.width, out.height);
        exit(1);
    }
    if (out.pixels[0 * 6 + 0] != CA || /* RH top-left                */
        out.pixels[5 * 6 + 5] != CB || /* SH bottom-right            */
        out.pixels[2 * 6 + 2] != CB || /* overlap, SH drawn last     */
        out.pixels[0 * 6 + 5] != 0) {  /* background corner          */
        fprintf(stderr, "negative placement wrong\n");
        exit(1);
    }
    d2r_uc_frame_free(&out);

    /* Transparency: SH's left column zeroed. Where the hole sits over RH
     * the earlier-drawn RH pixel shows through (canvas (2,2)); where
     * nothing is below it stays background (canvas (2,4)); the intact SH
     * column next to the hole is still CB. */
    for (unsigned y = 0; y < 4; y++) sh_storage[y * 4] = 0;
    rc = d2r_uc_compose(&cof, 0, 0, layers, NULL, &out);
    if (rc != D2R_UC_OK) {
        fprintf(stderr, "compose transparent failed\n");
        exit(1);
    }
    if (out.pixels[2 * 6 + 2] != CA || out.pixels[4 * 6 + 2] != 0 ||
        out.pixels[2 * 6 + 3] != CB) {
        fprintf(stderr, "transparent skip failed (%u %u %u)\n",
                out.pixels[2 * 6 + 2], out.pixels[4 * 6 + 2],
                out.pixels[2 * 6 + 3]);
        exit(1);
    }
    d2r_uc_frame_free(&out);

    /* Blend: SH overrides transparency with effect 1 (50% blend row).
     * Table: blend50[src * 256 + dst] = (src + dst) / 2. */
    static uint8_t blend50[256 * 256];
    for (unsigned s = 0; s < 256; s++) {
        for (unsigned d = 0; d < 256; d++) {
            blend50[s * 256 + d] = (uint8_t)((s + d) / 2);
        }
    }
    memset(sh_storage, CB, 16);
    layers[D2R_COF_SH].override_trans_lvl = 1;
    layers[D2R_COF_SH].draw_effect = D2R_COF_EFFECT_BLEND_50;
    const uint8_t *blend[D2R_COF_EFFECT_COUNT] = { NULL, blend50, NULL,
                                                   NULL, NULL };
    rc = d2r_uc_compose(&cof, 0, 0, layers, blend, &out);
    if (rc != D2R_UC_OK) {
        fprintf(stderr, "compose blend failed\n");
        exit(1);
    }
    /* Overlap blends CB over CA; SH-only blends CB over background 0. */
    uint8_t want_overlap = (uint8_t)((CB + CA) / 2);
    uint8_t want_solo = (uint8_t)(CB / 2);
    if (out.pixels[2 * 6 + 2] != want_overlap ||
        out.pixels[5 * 6 + 5] != want_solo) {
        fprintf(stderr, "blend wrong: overlap %u want %u, solo %u want %u\n",
                out.pixels[2 * 6 + 2], want_overlap, out.pixels[5 * 6 + 5],
                want_solo);
        exit(1);
    }
    /* No table supplied for the requested effect -> opaque fallback. */
    d2r_uc_frame_free(&out);
    const uint8_t *blend_null[D2R_COF_EFFECT_COUNT] = { NULL, NULL, NULL,
                                                        NULL, NULL };
    rc = d2r_uc_compose(&cof, 0, 0, layers, blend_null, &out);
    if (rc != D2R_UC_OK || out.pixels[2 * 6 + 2] != CB) {
        fprintf(stderr, "blend fallback should be opaque\n");
        exit(1);
    }
    /* Override byte unset -> effect ignored entirely. */
    d2r_uc_frame_free(&out);
    layers[D2R_COF_SH].override_trans_lvl = 0;
    rc = d2r_uc_compose(&cof, 0, 0, layers, blend, &out);
    if (rc != D2R_UC_OK || out.pixels[2 * 6 + 2] != CB) {
        fprintf(stderr, "override=0 must ignore draw_effect\n");
        exit(1);
    }
    d2r_uc_frame_free(&out);

    /* Missing layers everywhere -> empty canvas, no allocation. */
    memset(layers, 0, sizeof layers);
    rc = d2r_uc_compose(&cof, 0, 0, layers, NULL, &out);
    if (rc != D2R_UC_OK || out.width != 0 || out.pixels != NULL) {
        fprintf(stderr, "empty composite wrong\n");
        exit(1);
    }
    d2r_uc_frame_free(&out);

    /* One layer present only -> its exact box, unshifted. */
    layers[D2R_COF_RH].present = 1;
    layers[D2R_COF_RH].dir = &rh_dir;
    rc = d2r_uc_compose(&cof, 0, 0, layers, NULL, &out);
    if (rc != D2R_UC_OK || out.min_x != -4 || out.min_y != -4 ||
        out.width != 4 || out.height != 4 || out.pixels[0] != CA) {
        fprintf(stderr, "single-layer composite wrong\n");
        exit(1);
    }
    d2r_uc_frame_free(&out);

    /* A layer whose direction holds fewer frames than the COF asks for
     * must be a clean range error. */
    layers[D2R_COF_SH].present = 1;
    rc = d2r_uc_compose(&cof, 0, 1, layers, NULL, &out);
    if (rc != D2R_UC_ERR_RANGE) {
        fprintf(stderr, "short layer should be ERR_RANGE, got %s\n",
                d2r_uc_errstr(rc));
        exit(1);
    }

    /* Oversized union canvas (present pixels, absurd box). */
    static uint8_t big_storage[16];
    static d2r_dcc_frame big_frames[1];
    d2r_dcc_dir big_dir;
    make_dir(&big_dir, big_frames, big_storage, 16, 1, 0, 0, 40000, 4, CA);
    layers[D2R_COF_SH].dir = &big_dir;
    rc = d2r_uc_compose(&cof, 0, 0, layers, NULL, &out);
    if (rc != D2R_UC_ERR_TOO_BIG) {
        fprintf(stderr, "huge canvas should be ERR_TOO_BIG, got %s\n",
                d2r_uc_errstr(rc));
        exit(1);
    }

    /* Argument errors. */
    if (d2r_uc_compose(&cof, 2, 0, layers, NULL, &out) != D2R_UC_ERR_ARG ||
        d2r_uc_compose(&cof, 0, 2, layers, NULL, &out) != D2R_UC_ERR_ARG ||
        d2r_uc_compose(NULL, 0, 0, layers, NULL, &out) != D2R_UC_ERR_ARG ||
        d2r_uc_compose(&cof, 0, 0, NULL, NULL, &out) != D2R_UC_ERR_ARG ||
        d2r_uc_compose(&cof, 0, 0, layers, NULL, NULL) != D2R_UC_ERR_ARG) {
        fprintf(stderr, "compose arg errors wrong\n");
        exit(1);
    }

    puts("  unitcomp compose details: exact");
}

/* ------------------------------------------------------------------ *
 * 3. Real-asset smoke
 * ------------------------------------------------------------------ */

typedef struct {
    const char *cof_name; /* animdata key + COF base, e.g. "BATNHTH"     */
    const char *cof_file; /* extracted COF under <root>/data/global      */
    const char *tag;      /* output file tag                             */
    d2r_uc_class cls;
    const char *token;
    const char *mode;
    /* Component -> item code for the DCC name; code NULL ends the list.
     * A component the COF mentions but that is absent here is skipped
     * (exactly like an unequipped slot in the game). */
    struct {
        unsigned comp;
        const char *code;
    } layers[9];
} unit_spec;

static d2r_palette g_pal;
static const uint8_t *g_blend[D2R_COF_EFFECT_COUNT];

static void load_dir_for(const char *dcc_path, uint32_t dir,
                         d2r_dcc *parsed, d2r_dcc_dir *decoded) {
    size_t len = 0;
    uint8_t *bytes = NULL;
    int rc = d2r_dcc_from_file(parsed, dcc_path, &bytes, &len);
    if (rc != D2R_DCC_OK) {
        fprintf(stderr, "FAIL: dcc %s: %s\n", dcc_path, d2r_dcc_errstr(rc));
        exit(1);
    }
    /* The parsed file borrows `bytes` (direction offsets point into it),
     * so decode while it is alive; decoded pixels are separate. */
    rc = d2r_dcc_decode_direction(parsed, dir, decoded);
    if (rc != D2R_DCC_OK) {
        fprintf(stderr, "FAIL: dcc %s dir %u: %s\n", dcc_path, dir,
                d2r_dcc_errstr(rc));
        exit(1);
    }
    free(bytes);
}

/* Compose all frames of one direction into a horizontal strip PPM. */
static void compose_strip(const d2r_cof *cof, uint32_t dir,
                          const d2r_uc_layer *layers, const char *tag,
                          const char *out_dir) {
    uint32_t frames = cof->frames_per_dir;
    d2r_uc_frame *fr = (d2r_uc_frame *)calloc(frames, sizeof *fr);
    if (fr == NULL) exit(1);

    long long total_w = 0;
    uint32_t max_h = 0;
    for (uint32_t f = 0; f < frames; f++) {
        int rc = d2r_uc_compose(cof, dir, f, layers, g_blend, &fr[f]);
        if (rc != D2R_UC_OK) {
            fprintf(stderr, "FAIL: compose %s d%u f%u: %s\n", tag, dir, f,
                    d2r_uc_errstr(rc));
            exit(1);
        }
        total_w += fr[f].width;
        if (fr[f].height > max_h) max_h = fr[f].height;
    }
    total_w += frames ? frames - 1 : 0; /* 1px gaps between frames */

    char path[512];
    snprintf(path, sizeof path, "%s/unit_%s_d%u.ppm", out_dir, tag, dir);
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        perror(path);
        exit(1);
    }
    fprintf(fp, "P6\n%lld %u\n255\n", total_w, max_h);
    for (uint32_t y = 0; y < max_h; y++) {
        for (uint32_t f = 0; f < frames; f++) {
            if (f > 0) { /* 1px gap between frames */
                static const uint8_t gap[3] = { 32, 32, 32 };
                fwrite(gap, 1, 3, fp);
            }
            for (uint32_t x = 0; x < fr[f].width; x++) {
                uint8_t idx =
                    (y < fr[f].height)
                        ? fr[f].pixels[(size_t)y * fr[f].width + x]
                        : 0;
                uint8_t rgb[3];
                if (idx == 0) {
                    rgb[0] = rgb[1] = rgb[2] = 32; /* background grey  */
                } else {
                    uint32_t c = g_pal.c[idx];
                    rgb[0] = d2r_rgba_r(c);
                    rgb[1] = d2r_rgba_g(c);
                    rgb[2] = d2r_rgba_b(c);
                }
                fwrite(rgb, 1, 3, fp);
            }
        }
    }
    fclose(fp);

    for (uint32_t f = 0; f < frames; f++) d2r_uc_frame_free(&fr[f]);
    free(fr);
    printf("    wrote %s (%lld x %u)\n", path, total_w, max_h);
}

static void run_unit(const char *root, const char *out_dir,
                     const unit_spec *spec, const d2r_animdata *ad) {
    printf("  %s (%s %s):\n", spec->cof_name, spec->token, spec->mode);

    char mpq[512], fs[512], full[768];

    d2r_cof cof;
    memset(&cof, 0, sizeof cof);
    snprintf(full, sizeof full, "%s/data/global/%s", root, spec->cof_file);
    int rc = d2r_cof_from_file(&cof, full, NULL, NULL);
    if (rc != D2R_COF_OK) {
        fprintf(stderr, "FAIL: cof %s: %s\n", full, d2r_cof_errstr(rc));
        exit(1);
    }
    printf("    cof: layers=%u frames=%u dirs=%u anim_rate=%u\n",
           cof.layer_count, cof.frames_per_dir, cof.direction_count,
           cof.anim_rate);

    /* animdata cross-check: record must exist and agree with the COF. */
    long rec = d2r_animdata_find(ad, spec->cof_name, 0);
    if (rec < 0) {
        fprintf(stderr, "FAIL: animdata has no %s\n", spec->cof_name);
        exit(1);
    }
    const d2r_animdata_record *r = &ad->records[rec];
    printf("    animdata: frames=%u speed=%u (~%u fps) bucket=%u\n",
           r->frames_per_dir, r->speed, D2R_ANIMDATA_FPS(r->speed),
           r->block);
    if (r->frames_per_dir != cof.frames_per_dir) {
        fprintf(stderr, "FAIL: animdata frames %u != cof frames %u\n",
                r->frames_per_dir, cof.frames_per_dir);
        exit(1);
    }
    if (r->speed != cof.anim_rate) {
        fprintf(stderr, "FAIL: animdata speed %u != cof anim_rate %u\n",
                r->speed, cof.anim_rate);
        exit(1);
    }

    /* Per-layer DCCs: resolve like the game, decode directions 0 and 4,
     * cross-check each header against the COF. */
    static d2r_dcc parsed[2][16];
    static d2r_dcc_dir decoded[2][16];
    d2r_uc_layer layers[D2R_COF_COMPONENT_COUNT];
    memset(layers, 0, sizeof layers);
    memset(parsed, 0, sizeof parsed);
    memset(decoded, 0, sizeof decoded);

    static const uint32_t k_dirs[2] = { 0, 4 };
    for (uint32_t di = 0; di < 2; di++) {
        for (uint32_t li = 0; li < cof.layer_count; li++) {
            unsigned comp = (unsigned)cof.layer[li].component;
            const char *code = NULL;
            for (unsigned k = 0; k < 9 && spec->layers[k].code != NULL;
                 k++) {
                if (spec->layers[k].comp == comp) code = spec->layers[k].code;
            }
            if (code == NULL) continue; /* unequipped slot: skip        */

            rc = d2r_uc_layer_path(mpq, sizeof mpq, spec->cls, spec->token,
                                   comp, code, spec->mode,
                                   cof.layer[li].weapon_class, "dcc");
            if (rc != D2R_UC_OK) {
                fprintf(stderr, "FAIL: layer path: %s\n",
                        d2r_uc_errstr(rc));
                exit(1);
            }
            d2r_uc_fs_path(fs, sizeof fs, mpq);
            snprintf(full, sizeof full, "%s/%s", root, fs);

            load_dir_for(full, k_dirs[di], &parsed[di][li],
                         &decoded[di][li]);

            if (di == 0) {
                printf("    layer %2s: %s (dcc frames=%u streams_exact=%u)\n",
                       d2r_cof_component_name(comp), fs,
                       parsed[0][li].frames_per_direction,
                       decoded[0][li].streams_exact);
                if (parsed[0][li].frames_per_direction !=
                    cof.frames_per_dir) {
                    fprintf(stderr, "FAIL: %s frames %u != cof %u\n", fs,
                            parsed[0][li].frames_per_direction,
                            cof.frames_per_dir);
                    exit(1);
                }
                if (parsed[0][li].directions != cof.direction_count) {
                    fprintf(stderr, "FAIL: %s dirs %u != cof %u\n", fs,
                            parsed[0][li].directions,
                            cof.direction_count);
                    exit(1);
                }
                layers[comp].present = 1;
                layers[comp].override_trans_lvl =
                    cof.layer[li].override_trans_lvl;
                layers[comp].draw_effect = cof.layer[li].draw_effect;
            } else if (parsed[1][li].frames_per_direction !=
                       cof.frames_per_dir) {
                fprintf(stderr, "FAIL: %s dir-4 frames mismatch\n", fs);
                exit(1);
            }
            /* Point the composer at THIS direction's decoded frames. */
            layers[comp].dir = &decoded[di][li];
        }
        compose_strip(&cof, k_dirs[di], layers, spec->tag, out_dir);
    }

    for (uint32_t di = 0; di < 2; di++) {
        for (uint32_t li = 0; li < cof.layer_count; li++) {
            if (parsed[di][li].data != NULL) {
                d2r_dcc_dir_free(&decoded[di][li]);
                d2r_dcc_free(&parsed[di][li]);
            }
        }
    }
    d2r_cof_free(&cof);
}

static int smoke_main(const char *root, const char *out_dir) {
    char full[768];

    snprintf(full, sizeof full, "%s/palette/act1/pal.dat", root);
    int rc = d2r_pal_from_dat_file(&g_pal, full);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "FAIL: palette %s: %s\n", full, d2r_pal_errstr(rc));
        return 1;
    }
    snprintf(full, sizeof full, "%s/pal/act1.pl2", root);
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    d2r_pl2 pl2;
    memset(&pl2, 0, sizeof pl2);
    rc = d2r_pl2_from_file(&pl2, full, &pl2_bytes, &pl2_len);
    if (rc == D2R_PAL_OK) {
        g_blend[D2R_COF_EFFECT_BLEND_25] = pl2.blend25;
        g_blend[D2R_COF_EFFECT_BLEND_50] = pl2.blend50;
        g_blend[D2R_COF_EFFECT_BLEND_75] = pl2.blend75;
        g_blend[D2R_COF_EFFECT_SCREEN] = pl2.screen;
        g_blend[D2R_COF_EFFECT_MULTIPLY] = pl2.multiplicative;
    } else {
        printf("  (no pl2 at %s: %s — layers draw opaque)\n", full,
               d2r_pal_errstr(rc));
    }

    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);
    snprintf(full, sizeof full, "%s/data/global/animdata.d2", root);
    rc = d2r_animdata_from_file(&ad, full);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "FAIL: animdata %s: %s\n", full,
                d2r_animdata_errstr(rc));
        return 1;
    }
    printf("animdata: %u records\n", ad.record_count);

    static const unit_spec specs[] = {
        { "BATNHTH", "chars/BA/batnhth.cof", "BA_TN", D2R_UC_CHARS, "BA", "TN",
          { { D2R_COF_HD, "LIT" }, { D2R_COF_TR, "LIT" },
            { D2R_COF_LG, "LIT" }, { D2R_COF_RA, "LIT" },
            { D2R_COF_LA, "LIT" }, { D2R_COF_S1, "LIT" },
            { D2R_COF_S2, "LIT" }, { 0, NULL } } },
        { "BAWLHTH", "chars/BA/bawlhth.cof", "BA_WL", D2R_UC_CHARS, "BA", "WL",
          { { D2R_COF_HD, "LIT" }, { D2R_COF_TR, "LIT" },
            { D2R_COF_LG, "LIT" }, { D2R_COF_RA, "LIT" },
            { D2R_COF_LA, "LIT" }, { D2R_COF_S1, "LIT" },
            { D2R_COF_S2, "LIT" }, { 0, NULL } } },
        { "FANUHTH", "monsters/FA/fanuhth.cof", "FA_NU", D2R_UC_MONSTERS, "FA", "NU",
          { { D2R_COF_TR, "LIT" }, { D2R_COF_S1, "LIT" },
            { D2R_COF_RH, "CLB" }, { D2R_COF_SH, "SML" }, { 0, NULL } } },
        { "FAWLHTH", "monsters/FA/fawlhth.cof", "FA_WL", D2R_UC_MONSTERS, "FA", "WL",
          { { D2R_COF_TR, "LIT" }, { D2R_COF_S1, "LIT" },
            { D2R_COF_RH, "CLB" }, { D2R_COF_SH, "SML" }, { 0, NULL } } },
    };

    for (size_t i = 0; i < sizeof specs / sizeof specs[0]; i++) {
        run_unit(root, out_dir, &specs[i], &ad);
    }

    d2r_animdata_free(&ad);
    free(pl2_bytes);
    puts("unitcomp smoke: OK");
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 3) return smoke_main(argv[1], argv[2]);
    test_paths();
    test_compose_order_flip();
    test_compose_details();
    puts("runtime unitcomp: PASS");
    return 0;
}
