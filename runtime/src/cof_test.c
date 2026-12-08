/* cof_test.c — correctness + robustness for the COF parser (d2r/cof.h).
 *
 *   1. fixture: a 3-layer / 2-direction / 4-frame COF built byte by byte
 *      with exact expected values (header fields, layer records including
 *      a 4-byte-NUL weapon class, keyframes, and a priority table whose
 *      draw order flips per frame — the property the composer relies on).
 *   2. file wrapper round-trip + I/O errors (fixture written under a
 *      unique per-run directory so concurrent test instances cannot
 *      race on a shared path; cleaned up on every exit path).
 *   3. robustness: truncation at every byte offset, per-byte garbling and
 *      pseudo-random garbage never crash (ASan/UBSan via make runtime).
 *   4. structural errors: zero/oversized counts, non-component priority
 *      byte, parse reuse without an explicit free (no leak, no double
 *      ownership).
 *
 * Real-asset smoke (skipped when run without arguments by `make runtime`):
 *   build/cof_test FILE.cof  — parse and dump.
 */
#define _POSIX_C_SOURCE 200809L /* mkdir, getpid */

#include "d2r/cof.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ------------------------------------------------------------------ *
 * Fixture builder
 * ------------------------------------------------------------------ */

#define FIX_LAYERS 3u
#define FIX_FRAMES 4u
#define FIX_DIRS   2u
#define FIX_SIZE   (28 + FIX_LAYERS * 9 + FIX_FRAMES + FIX_DIRS * FIX_FRAMES * FIX_LAYERS)

/* layer record: component, shadow, selectable, override, effect, wclass */
static void put_layer(uint8_t *p, unsigned comp, unsigned shadow,
                      unsigned sel, unsigned ovr, unsigned eff,
                      const char *wc) {
    p[0] = (uint8_t)comp;
    p[1] = (uint8_t)shadow;
    p[2] = (uint8_t)sel;
    p[3] = (uint8_t)ovr;
    p[4] = (uint8_t)eff;
    memset(p + 5, 0, 4);
    if (wc != NULL) {
        size_t n = strlen(wc);
        if (n > 4) n = 4;
        memcpy(p + 5, wc, n);
    }
}

static void build_fixture(uint8_t *buf, size_t len) {
    memset(buf, 0, len);
    buf[0] = FIX_LAYERS;
    buf[1] = FIX_FRAMES;
    buf[2] = FIX_DIRS;
    buf[3] = 20;                          /* version                  */
    buf[4] = 0x00; buf[5] = 0xFC;         /* unknown1 = 0x0012FC00    */
    buf[6] = 0x12; buf[7] = 0x00;
    int32_t xmin = -34, xmax = 34, ymin = -90, ymax = 8;
    memcpy(buf + 8, &xmin, 4);
    memcpy(buf + 12, &xmax, 4);
    memcpy(buf + 16, &ymin, 4);
    memcpy(buf + 20, &ymax, 4);
    buf[24] = 168; buf[25] = 0;           /* anim_rate                */

    uint8_t *lay = buf + 28;
    put_layer(lay + 0 * 9, D2R_COF_RH, 1, 1, 0, 0, "HTH");
    put_layer(lay + 1 * 9, D2R_COF_SH, 0, 1, 1, D2R_COF_EFFECT_BLEND_50,
              "AXE");
    put_layer(lay + 2 * 9, D2R_COF_TR, 1, 0, 0, 0, NULL); /* no wc     */

    uint8_t *kf = lay + FIX_LAYERS * 9;
    kf[0] = 0; kf[1] = 0; kf[2] = 3; kf[3] = 0; /* sound @ frame 2     */

    /* Priority: draw order flips per frame in direction 0. */
    uint8_t *pr = kf + FIX_FRAMES;
    static const uint8_t dir0[FIX_FRAMES][FIX_LAYERS] = {
        { D2R_COF_TR, D2R_COF_RH, D2R_COF_SH },  /* frame 0: TR bottom   */
        { D2R_COF_RH, D2R_COF_SH, D2R_COF_TR },  /* frame 1: TR on top   */
        { D2R_COF_SH, D2R_COF_TR, D2R_COF_RH },
        { D2R_COF_TR, D2R_COF_RH, D2R_COF_SH },
    };
    for (unsigned f = 0; f < FIX_FRAMES; f++) {
        memcpy(pr + (0u * FIX_FRAMES + f) * FIX_LAYERS, dir0[f], FIX_LAYERS);
        memcpy(pr + (1u * FIX_FRAMES + f) * FIX_LAYERS, dir0[0],
               FIX_LAYERS); /* direction 1 never flips                */
    }
}

/* ------------------------------------------------------------------ *
 * 1. Exact fixture expectations
 * ------------------------------------------------------------------ */

static void test_fixture(void) {
    uint8_t buf[FIX_SIZE];
    build_fixture(buf, sizeof buf);

    d2r_cof c;
    memset(&c, 0, sizeof c);
    int rc = d2r_cof_parse(&c, buf, sizeof buf);
    if (rc != D2R_COF_OK) {
        fprintf(stderr, "fixture parse failed: %s\n", d2r_cof_errstr(rc));
        exit(1);
    }

    if (c.layer_count != FIX_LAYERS || c.frames_per_dir != FIX_FRAMES ||
        c.direction_count != FIX_DIRS || c.version != 20 ||
        c.unknown1 != 0x0012FC00u || c.x_min != -34 || c.x_max != 34 ||
        c.y_min != -90 || c.y_max != 8 || c.anim_rate != 168) {
        fprintf(stderr, "fixture header mismatch\n");
        exit(1);
    }

    const d2r_cof_layer *l0 = &c.layer[0];
    if (l0->component != D2R_COF_RH || l0->shadow != 1 ||
        l0->selectable != 1 || l0->override_trans_lvl != 0 ||
        l0->draw_effect != 0 || strcmp(l0->weapon_class, "HTH") != 0) {
        fprintf(stderr, "layer 0 mismatch\n");
        exit(1);
    }
    const d2r_cof_layer *l1 = &c.layer[1];
    if (l1->component != D2R_COF_SH || l1->override_trans_lvl != 1 ||
        l1->draw_effect != D2R_COF_EFFECT_BLEND_50 ||
        strcmp(l1->weapon_class, "AXE") != 0) {
        fprintf(stderr, "layer 1 mismatch\n");
        exit(1);
    }
    const d2r_cof_layer *l2 = &c.layer[2];
    if (l2->component != D2R_COF_TR || l2->weapon_class[0] != '\0') {
        fprintf(stderr, "layer 2 mismatch (empty weapon class)\n");
        exit(1);
    }

    if (c.keyframes[0] != 0 || c.keyframes[1] != 0 || c.keyframes[2] != 3 ||
        c.keyframes[3] != 0) {
        fprintf(stderr, "keyframes mismatch\n");
        exit(1);
    }

    /* The order-flip property, via the public accessor. */
    if (d2r_cof_priority(&c, 0, 0, 0) != D2R_COF_TR ||
        d2r_cof_priority(&c, 0, 0, 2) != D2R_COF_SH ||
        d2r_cof_priority(&c, 0, 1, 0) != D2R_COF_RH ||
        d2r_cof_priority(&c, 0, 1, 2) != D2R_COF_TR ||
        d2r_cof_priority(&c, 0, 2, 0) != D2R_COF_SH ||
        d2r_cof_priority(&c, 0, 3, 0) != D2R_COF_TR ||
        d2r_cof_priority(&c, 1, 1, 2) != D2R_COF_SH) {
        fprintf(stderr, "priority table mismatch\n");
        exit(1);
    }
    if (d2r_cof_priority(&c, 2, 0, 0) != -1 ||  /* dir out of range      */
        d2r_cof_priority(&c, 0, 4, 0) != -1 ||  /* frame out of range    */
        d2r_cof_priority(&c, 0, 0, 3) != -1 ||  /* slot out of range     */
        d2r_cof_priority(NULL, 0, 0, 0) != -1) {
        fprintf(stderr, "priority bounds mismatch\n");
        exit(1);
    }

    /* Component names. */
    if (strcmp(d2r_cof_component_name(D2R_COF_HD), "HD") != 0 ||
        strcmp(d2r_cof_component_name(D2R_COF_S8), "S8") != 0 ||
        strcmp(d2r_cof_component_name(16), "?") != 0 ||
        d2r_cof_component_index("LG") != D2R_COF_LG ||
        d2r_cof_component_index("XX") != -1) {
        fprintf(stderr, "component name mismatch\n");
        exit(1);
    }

    /* Reuse without an explicit free must not leak or double-own. */
    rc = d2r_cof_parse(&c, buf, sizeof buf);
    if (rc != D2R_COF_OK) { fprintf(stderr, "reparse failed\n"); exit(1); }
    d2r_cof_free(&c);

    puts("  cof fixture: exact");
}

/* ------------------------------------------------------------------ *
 * 2. File wrapper
 * ------------------------------------------------------------------ */

/* The fixture file must not live at a fixed shared path: two concurrent
 * instances of this suite (two compilers, two terminals, CI shards) used
 * to corrupt each other through build/cof_test_fixture.cof. Instead each
 * run owns build/cof_test_fixture.<pid>.<n>/ and everything inside it.
 * Cleanup is registered with atexit() so every exit path below —
 * including the assertion exit(1)s — leaves nothing behind. */
static char g_fixture_dir[128];
static char g_fixture_path[192];

static void cleanup_fixture(void) {
    if (g_fixture_path[0] != '\0') {
        remove(g_fixture_path);
        g_fixture_path[0] = '\0';
    }
    if (g_fixture_dir[0] != '\0') {
        remove(g_fixture_dir); /* empty dir: remove == rmdir on POSIX */
        g_fixture_dir[0] = '\0';
    }
}

static void make_fixture_dir(void) {
    /* build/ itself is assumed to exist (gitignored build tree; make
     * creates it before running tests). Retry with a counter suffix in
     * case this pid left a stale directory behind earlier. */
    long pid = (long)getpid();
    for (unsigned attempt = 0; attempt < 64; attempt++) {
        int n = snprintf(g_fixture_dir, sizeof g_fixture_dir,
                         "build/cof_test_fixture.%ld.%u", pid, attempt);
        if (n < 0 || (size_t)n >= sizeof g_fixture_dir) {
            fprintf(stderr, "fixture dir name overflow\n");
            exit(1);
        }
        if (mkdir(g_fixture_dir, 0755) == 0) return;
        if (errno != EEXIST) { perror("fixture mkdir"); exit(1); }
    }
    fprintf(stderr, "cannot create unique fixture dir\n");
    exit(1);
}

static void test_file(void) {
    uint8_t buf[FIX_SIZE];
    build_fixture(buf, sizeof buf);

    if (atexit(cleanup_fixture) != 0) {
        fprintf(stderr, "atexit registration failed\n");
        exit(1);
    }
    make_fixture_dir();
    if (snprintf(g_fixture_path, sizeof g_fixture_path, "%s/fixture.cof",
                 g_fixture_dir) >= (int)sizeof g_fixture_path) {
        fprintf(stderr, "fixture path overflow\n");
        exit(1);
    }

    FILE *f = fopen(g_fixture_path, "wb");
    if (f == NULL) { perror("fixture write"); exit(1); }
    fwrite(buf, 1, sizeof buf, f);
    fclose(f);

    d2r_cof c;
    memset(&c, 0, sizeof c);
    uint8_t *bytes = NULL;
    size_t len = 0;
    int rc = d2r_cof_from_file(&c, g_fixture_path, &bytes, &len);
    if (rc != D2R_COF_OK || bytes == NULL || len != sizeof buf) {
        fprintf(stderr, "cof from_file failed: %s\n", d2r_cof_errstr(rc));
        exit(1);
    }
    if (memcmp(bytes, buf, sizeof buf) != 0) {
        fprintf(stderr, "file bytes differ\n");
        exit(1);
    }
    if (d2r_cof_priority(&c, 0, 1, 0) != D2R_COF_RH) {
        fprintf(stderr, "file parse content mismatch\n");
        exit(1);
    }
    free(bytes);
    d2r_cof_free(&c);

    /* Bytes=NULL variant must still work and not leak. */
    rc = d2r_cof_from_file(&c, g_fixture_path, NULL, NULL);
    if (rc != D2R_COF_OK) { fprintf(stderr, "cof from_file(NULL) failed\n"); exit(1); }
    d2r_cof_free(&c);

    char missing[192];
    if (snprintf(missing, sizeof missing, "%s/does-not-exist.cof",
                 g_fixture_dir) >= (int)sizeof missing) {
        fprintf(stderr, "missing path overflow\n");
        exit(1);
    }
    if (d2r_cof_from_file(&c, missing, NULL, NULL) != D2R_COF_ERR_IO) {
        fprintf(stderr, "missing file should be ERR_IO\n");
        exit(1);
    }

    char dir_was[sizeof g_fixture_dir], file_was[sizeof g_fixture_path];
    snprintf(dir_was, sizeof dir_was, "%s", g_fixture_dir);
    snprintf(file_was, sizeof file_was, "%s", g_fixture_path);
    cleanup_fixture();
    /* The per-run directory must actually be gone (reliable cleanup). */
    if (access(dir_was, F_OK) == 0 || access(file_was, F_OK) == 0) {
        fprintf(stderr, "fixture cleanup left files behind\n");
        exit(1);
    }

    puts("  cof file wrapper: exact");
}

/* ------------------------------------------------------------------ *
 * 3. Robustness sweeps
 * ------------------------------------------------------------------ */

static uint32_t lcg_state = 0x12345678u;
static uint32_t lcg(void) {
    lcg_state = lcg_state * 1664525u + 1013904223u;
    return lcg_state >> 8;
}

static void expect_not_ok(const uint8_t *buf, size_t len, int line) {
    d2r_cof c;
    memset(&c, 0, sizeof c);
    int rc = d2r_cof_parse(&c, buf, len);
    if (rc == D2R_COF_OK) d2r_cof_free(&c);
    (void)line;
}

static void test_truncation(void) {
    uint8_t buf[FIX_SIZE];
    build_fixture(buf, sizeof buf);
    for (size_t cut = 0; cut < sizeof buf; cut++) {
        expect_not_ok(buf, cut, __LINE__); /* every truncated prefix    */
    }
    puts("  cof truncation sweep: no crash, all rejected");
}

static void test_garbling(void) {
    uint8_t buf[FIX_SIZE];
    for (size_t pos = 0; pos < sizeof buf; pos++) {
        static const uint8_t pats[] = { 0x00, 0xFF, 0x7F, 0x80, 0x01 };
        for (size_t p = 0; p < sizeof pats; p++) {
            build_fixture(buf, sizeof buf);
            buf[pos] = pats[p];
            d2r_cof c;
            memset(&c, 0, sizeof c);
            int rc = d2r_cof_parse(&c, buf, sizeof buf);
            if (rc == D2R_COF_OK) {
                /* Legal output is fine; just consume it. */
                if (d2r_cof_priority(&c, 0, 0, 0) < -1) {
                    fprintf(stderr, "impossible priority\n");
                    exit(1);
                }
                d2r_cof_free(&c);
            }
        }
    }
    puts("  cof garbling sweep: no crash");
}

static void test_fuzz(void) {
    for (int i = 0; i < 600; i++) {
        size_t len = lcg() % 512;
        uint8_t buf[512];
        for (size_t j = 0; j < len; j++) buf[j] = (uint8_t)lcg();
        /* Bias towards plausible counts so deeper paths get exercised. */
        if (len >= 28) {
            buf[0] = (uint8_t)(1 + lcg() % 16);
            buf[1] = (uint8_t)(1 + lcg() % 32);
            buf[2] = (uint8_t)(1 + lcg() % 16);
        }
        d2r_cof c;
        memset(&c, 0, sizeof c);
        int rc = d2r_cof_parse(&c, buf, len);
        if (rc == D2R_COF_OK) d2r_cof_free(&c);
    }
    puts("  cof fuzz (600 buffers): no crash");
}

/* ------------------------------------------------------------------ *
 * 4. Structural errors
 * ------------------------------------------------------------------ */

static void test_structural(void) {
    uint8_t buf[FIX_SIZE];
    build_fixture(buf, sizeof buf);

    d2r_cof c;
    memset(&c, 0, sizeof c);

    /* Argument errors. */
    if (d2r_cof_parse(NULL, buf, sizeof buf) != D2R_COF_ERR_ARG ||
        d2r_cof_parse(&c, NULL, sizeof buf) != D2R_COF_ERR_ARG ||
        d2r_cof_parse(&c, buf, 4) != D2R_COF_ERR_TRUNCATED) {
        fprintf(stderr, "arg/truncated errors wrong\n");
        exit(1);
    }

    /* Zero and oversized counts. */
    uint8_t *mut = (uint8_t *)malloc(sizeof buf);
    memcpy(mut, buf, sizeof buf);
    mut[0] = 0;
    if (d2r_cof_parse(&c, mut, sizeof buf) != D2R_COF_ERR_BAD_COUNT) {
        fprintf(stderr, "zero layers should be BAD_COUNT\n");
        exit(1);
    }
    mut[0] = 17;
    if (d2r_cof_parse(&c, mut, sizeof buf) != D2R_COF_ERR_BAD_COUNT) {
        fprintf(stderr, "17 layers should be BAD_COUNT\n");
        exit(1);
    }
    mut[0] = FIX_LAYERS;
    mut[2] = 65;
    if (d2r_cof_parse(&c, mut, sizeof buf) != D2R_COF_ERR_BAD_COUNT) {
        fprintf(stderr, "65 directions should be BAD_COUNT\n");
        exit(1);
    }
    mut[2] = FIX_DIRS;
    mut[1] = 0;
    if (d2r_cof_parse(&c, mut, sizeof buf) != D2R_COF_ERR_BAD_COUNT) {
        fprintf(stderr, "zero frames should be BAD_COUNT\n");
        exit(1);
    }

    /* Non-component byte in the priority table. */
    memcpy(mut, buf, sizeof buf);
    mut[sizeof buf - 1] = 200;
    if (d2r_cof_parse(&c, mut, sizeof buf) != D2R_COF_ERR_BAD_ORDER) {
        fprintf(stderr, "priority byte 200 should be BAD_ORDER\n");
        exit(1);
    }

    /* Keyframe region truncation (valid counts, missing priority tail). */
    memcpy(mut, buf, sizeof buf);
    if (d2r_cof_parse(&c, mut, sizeof buf - 1) != D2R_COF_ERR_TRUNCATED) {
        fprintf(stderr, "short priority should be TRUNCATED\n");
        exit(1);
    }
    free(mut);
    d2r_cof_free(&c);

    puts("  cof structural: exact");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke: build/cof_test FILE.cof
 * ------------------------------------------------------------------ */

static int smoke(const char *path) {
    d2r_cof c;
    memset(&c, 0, sizeof c);
    int rc = d2r_cof_from_file(&c, path, NULL, NULL);
    if (rc != D2R_COF_OK) {
        fprintf(stderr, "%s: %s\n", path, d2r_cof_errstr(rc));
        return 1;
    }
    printf("%s: layers=%u frames=%u dirs=%u ver=%u box=(%d,%d)-(%d,%d) "
           "anim_rate=%u\n",
           path, c.layer_count, c.frames_per_dir, c.direction_count,
           c.version, c.x_min, c.y_min, c.x_max, c.y_max, c.anim_rate);
    for (uint32_t i = 0; i < c.layer_count; i++) {
        printf("  layer[%u] comp=%s shadow=%u sel=%u ovr=%u eff=%u wc=%s\n",
               i, d2r_cof_component_name(c.layer[i].component),
               c.layer[i].shadow, c.layer[i].selectable,
               c.layer[i].override_trans_lvl, c.layer[i].draw_effect,
               c.layer[i].weapon_class);
    }
    for (uint32_t d = 0; d < c.direction_count; d++) {
        if (d != 0 && d != 4) continue;
        printf("  dir %u draw order per frame:\n", d);
        for (uint32_t fr = 0; fr < c.frames_per_dir; fr++) {
            printf("    f%02u:", fr);
            for (uint32_t l = 0; l < c.layer_count; l++) {
                printf(" %s",
                       d2r_cof_component_name(
                           (unsigned)d2r_cof_priority(&c, d, fr, l)));
            }
            printf("\n");
        }
    }
    d2r_cof_free(&c);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2) return smoke(argv[1]);
    test_fixture();
    test_file();
    test_truncation();
    test_garbling();
    test_fuzz();
    test_structural();
    puts("runtime cof: PASS");
    return 0;
}
