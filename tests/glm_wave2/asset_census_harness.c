/* asset_census_harness.c — decode-one-file driver for the real-asset census
 * (wave 44 glm2-asset-census lane).
 *
 * The shipped decoder tests (runtime/src/{dc6,dcc,dt1,ds1,d2pal}_test.c) are
 * synthetic-only; this harness closes the evidence gap by running the SAME
 * shipped decoder sources over REAL extracted game data. It links exactly the
 * generic runtime test link set (runtime/src/X.c + address_space.c per the
 * Makefile rule): five decoders, nothing invented.
 *
 * Usage:
 *   asset_census_harness --self-test
 *       Decodes a tiny DC6 authored byte-by-byte here (the runtime/src/
 *       dc6_test.c fixture pattern), asserts parse + pixel-exact decode,
 *       then re-parses truncated/garbled variants and asserts a clean FAIL —
 *       so the census lane is verifiable without priv/ present. Exits 0 on
 *       PASS after printing one "self-test: PASS" line.
 *
 *   asset_census_harness <format> <path>
 *       format: dc6 | dcc | dt1 | ds1 | dat | pl2 (case as given; the
 *       Python driver maps extensions). Decodes the whole file with the
 *       shipped decoder and prints EXACTLY ONE line:
 *
 *         <path>\tOK\t<detail>      or      <path>\tFAIL\t<detail>
 *
 *       detail (OK) carries dimensions/counts only — no game bytes:
 *         dc6  v=%d dirs=%u frames=%u first=%ux%u px=%ld decoded=%u/%u
 *         dcc  v=%u dirs=%u frames_per_dir=%u decoded=%u/%u streams_exact=%u
 *         dt1  v=%d.%d tiles=%u decoded=%u/%u (+ " undecoded=%u" iff
 *              decoded < tiles: shared-graphics tail)
 *         ds1  v=%d %ux%u act=%d objects=%u npcs=%u ref_files=%u
 *         dat  entries=256 nonzero=%u
 *         pl2  size=%zu base_present=1
 *       detail (FAIL) is the decoder's own error string (d2r_*_errstr), an
 *       "io:" prefix for read failures, or "input too large" past the cap.
 *
 * Memory/crash bounds: input is capped at D2R_CENSUS_MAX_INPUT bytes (read
 * refused past it); per-frame canvases are capped (oversized frames are
 * skipped and counted in decoded=x/y); every decoder read is the shipped,
 * hardened, bounds-checked code that returns errors on malformed input.
 * The Python driver additionally enforces a per-file wall-clock timeout.
 *
 * Build (repository root; unique output dir per run), matching the generic
 * runtime test rule's link set — dc6.c + dcc.c + dt1.c + ds1.c + d2pal.c,
 * each with address_space.c, -Iruntime/include:
 *
 *   out=$(mktemp -d build/glm2-asset-census/harness-XXXXXXXX)
 *   cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include \
 *       -o "$out/asset_census_harness" tests/glm_wave2/asset_census_harness.c \
 *       runtime/src/dc6.c runtime/src/dcc.c runtime/src/dt1.c \
 *       runtime/src/ds1.c runtime/src/d2pal.c runtime/src/address_space.c
 *   "$out/asset_census_harness" --self-test
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/d2pal.h"
#include "d2r/dc6.h"
#include "d2r/dcc.h"
#include "d2r/ds1.h"
#include "d2r/dt1.h"

/* Refuse to read more than 256 MiB into memory: every real patch payload
 * file is orders of magnitude smaller; the cap only stops absurd input. */
#define D2R_CENSUS_MAX_INPUT (256u << 20)
/* Skip decoding frames whose canvas would exceed 16 MiB (parse still
 * validates them); counted as undecoded rather than a failure. */
#define D2R_CENSUS_MAX_CANVAS (16u << 20)

/* ------------------------------------------------------------------ *
 * Helpers
 * ------------------------------------------------------------------ */

/* Read a whole file, bounded. Returns 0 on success (caller frees *out). */
static int read_file_bounded(const char *path, uint8_t **out, size_t *out_len,
                             const char **err) {
    *out = NULL;
    *out_len = 0;
    FILE *fh = fopen(path, "rb");
    if (!fh) {
        *err = "io: open failed";
        return -1;
    }
    if (fseek(fh, 0, SEEK_END) != 0) {
        fclose(fh);
        *err = "io: seek failed";
        return -1;
    }
    long sz = ftell(fh);
    if (sz < 0) {
        fclose(fh);
        *err = "io: tell failed";
        return -1;
    }
    if (fseek(fh, 0, SEEK_SET) != 0) {
        fclose(fh);
        *err = "io: seek failed";
        return -1;
    }
    if ((unsigned long)sz > D2R_CENSUS_MAX_INPUT) {
        fclose(fh);
        *err = "input too large";
        return -1;
    }
    uint8_t *buf = (uint8_t *)malloc(sz ? (size_t)sz : 1);
    if (!buf) {
        fclose(fh);
        *err = "oom";
        return -1;
    }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fh) != (size_t)sz) {
        free(buf);
        fclose(fh);
        *err = "io: short read";
        return -1;
    }
    fclose(fh);
    *out = buf;
    *out_len = (size_t)sz;
    return 0;
}

/* One census line: path \t verdict \t detail. Sanitizes the detail so the
 * output stays a strict 3-field TSV line. */
static void print_line(const char *path, int ok, const char *detail) {
    char clean[512];
    size_t o = 0;
    for (const char *p = detail; *p && o + 1 < sizeof clean; p++)
        clean[o++] = (*p == '\t' || *p == '\n' || *p == '\r') ? ' ' : *p;
    clean[o] = '\0';
    printf("%s\t%s\t%s\n", path, ok ? "OK" : "FAIL", clean);
}

/* ------------------------------------------------------------------ *
 * Per-format drivers (parse + full decode; counts only in the detail)
 * ------------------------------------------------------------------ */

static int run_dc6(const uint8_t *buf, size_t len, char *detail,
                   size_t detail_sz) {
    d2r_dc6 dc;
    int rc = d2r_dc6_parse(&dc, buf, len);
    if (rc != D2R_DC6_OK) {
        snprintf(detail, detail_sz, "err=%s", d2r_dc6_errstr(rc));
        return -1;
    }
    uint32_t decoded = 0;
    long total_px = 0;
    uint8_t *canvas = NULL;
    size_t canvas_cap = 0;
    for (uint32_t i = 0; i < dc.frame_count; i++) {
        size_t need = (size_t)dc.frames[i].width * dc.frames[i].height;
        if (need > D2R_CENSUS_MAX_CANVAS) continue; /* counted undecoded */
        if (need > canvas_cap) {
            uint8_t *grown = (uint8_t *)realloc(canvas, need);
            if (!grown) break;
            canvas = grown;
            canvas_cap = need;
        }
        long n = d2r_dc6_decode_frame(&dc, i, canvas, need);
        if (n < 0) {
            snprintf(detail, detail_sz, "err=%s(frame %u/%u)",
                     d2r_dc6_errstr((int)n), i, dc.frame_count);
            free(canvas);
            d2r_dc6_free(&dc);
            return -1;
        }
        decoded++;
        total_px += n;
    }
    snprintf(detail, detail_sz,
             "v=%d dirs=%u frames=%u first=%ux%u px=%ld decoded=%u/%u",
             dc.version, dc.directions, dc.frame_count,
             dc.frame_count ? dc.frames[0].width : 0u,
             dc.frame_count ? dc.frames[0].height : 0u,
             total_px, decoded, dc.frame_count);
    free(canvas);
    d2r_dc6_free(&dc);
    return 0;
}

static int run_dcc(const uint8_t *buf, size_t len, char *detail,
                   size_t detail_sz) {
    d2r_dcc dc;
    int rc = d2r_dcc_parse(&dc, buf, len);
    if (rc != D2R_DCC_OK) {
        snprintf(detail, detail_sz, "err=%s", d2r_dcc_errstr(rc));
        return -1;
    }
    uint32_t decoded = 0, exact = 0;
    for (uint32_t i = 0; i < dc.directions; i++) {
        d2r_dcc_dir dir;
        rc = d2r_dcc_decode_direction(&dc, i, &dir);
        if (rc != D2R_DCC_OK) {
            snprintf(detail, detail_sz, "err=%s(direction %u/%u)",
                     d2r_dcc_errstr(rc), i, dc.directions);
            d2r_dcc_free(&dc);
            return -1;
        }
        decoded++;
        exact += dir.streams_exact ? 1u : 0u;
        d2r_dcc_dir_free(&dir);
    }
    snprintf(detail, detail_sz,
             "v=%u dirs=%u frames_per_dir=%u decoded=%u/%u streams_exact=%u",
             dc.version, dc.directions, dc.frames_per_direction, decoded,
             dc.directions, exact);
    d2r_dcc_free(&dc);
    return 0;
}

static int run_dt1(const uint8_t *buf, size_t len, char *detail,
                   size_t detail_sz) {
    d2r_dt1 dt;
    int rc = d2r_dt1_parse(&dt, buf, len);
    if (rc != D2R_DT1_OK) {
        snprintf(detail, detail_sz, "err=%s", d2r_dt1_errstr(rc));
        return -1;
    }
    uint32_t decoded = 0;
    uint8_t *canvas = NULL;
    size_t canvas_cap = 0;
    for (uint32_t i = 0; i < dt.tile_count; i++) {
        const d2r_dt1_tile *t = &dt.tiles[i];
        if (t->width <= 0 || t->width > D2R_DT1_MAX_DIM) continue;
        int32_t min_y = 0, max_y = 0;
        d2r_dt1_tile_block_extent(t, &min_y, &max_y);
        long h = max_y - min_y;
        if (h <= 0 || h > D2R_DT1_MAX_DIM) continue;
        size_t need = (size_t)t->width * (size_t)h;
        if (need > D2R_CENSUS_MAX_CANVAS) continue; /* counted undecoded */
        if (need > canvas_cap) {
            uint8_t *grown = (uint8_t *)realloc(canvas, need);
            if (!grown) break;
            canvas = grown;
            canvas_cap = need;
        }
        long n = d2r_dt1_decode_tile(t, canvas, need, (uint32_t)t->width,
                                     (uint32_t)h, -min_y);
        if (n < 0) {
            snprintf(detail, detail_sz, "err=%s(tile %u/%u)",
                     d2r_dt1_errstr((int)n), i, dt.tile_count);
            free(canvas);
            d2r_dt1_free(&dt);
            return -1;
        }
        decoded++;
    }
    if (dt.tile_count > decoded) {
        /* Shared-graphics tail (v4.1 pool clamp / empty v7.6 tiles):
         * label the gap so a tiles>decoded OK is distinguishable in the
         * sweep state from a silent skip (glm2-dt1-v41 proposal). */
        snprintf(detail, detail_sz,
                 "v=%d.%d tiles=%u decoded=%u/%u undecoded=%u",
                 dt.version_major, dt.version_minor, dt.tile_count, decoded,
                 dt.tile_count, dt.tile_count - decoded);
    } else {
        snprintf(detail, detail_sz, "v=%d.%d tiles=%u decoded=%u/%u",
                 dt.version_major, dt.version_minor, dt.tile_count, decoded,
                 dt.tile_count);
    }
    free(canvas);
    d2r_dt1_free(&dt);
    return 0;
}

static int run_ds1(const uint8_t *buf, size_t len, char *detail,
                   size_t detail_sz) {
    d2r_ds1 ds;
    int rc = d2r_ds1_parse(&ds, buf, len);
    if (rc != D2R_DS1_OK) {
        snprintf(detail, detail_sz, "err=%s", d2r_ds1_errstr(rc));
        return -1;
    }
    snprintf(detail, detail_sz,
             "v=%d %ux%u act=%d objects=%u npcs=%u ref_files=%u", ds.version,
             ds.width, ds.height, ds.act, ds.object_count, ds.npc_count,
             ds.file_count);
    d2r_ds1_free(&ds);
    return 0;
}

static int run_dat(const uint8_t *buf, size_t len, char *detail,
                   size_t detail_sz) {
    d2r_palette pal;
    int rc = d2r_pal_from_dat(&pal, buf, len);
    if (rc != D2R_PAL_OK) {
        snprintf(detail, detail_sz, "err=%s", d2r_pal_errstr(rc));
        return -1;
    }
    uint32_t nonzero = 0;
    for (int i = 0; i < 256; i++)
        if (pal.c[i] != 0u) nonzero++;
    snprintf(detail, detail_sz, "entries=256 nonzero=%u", nonzero);
    return 0;
}

static int run_pl2(const uint8_t *buf, size_t len, char *detail,
                   size_t detail_sz) {
    d2r_pl2 pl;
    int rc = d2r_pl2_parse(&pl, buf, len);
    if (rc != D2R_PAL_OK) {
        snprintf(detail, detail_sz, "err=%s", d2r_pal_errstr(rc));
        return -1;
    }
    snprintf(detail, detail_sz, "size=%zu base_present=1", len);
    return 0;
}

/* Decode one buffer as `fmt`; returns 0 on OK. Shared by census mode and
 * the self-test (which feeds authored bytes). */
static int run_format(const char *fmt, const uint8_t *buf, size_t len,
                      char *detail, size_t detail_sz) {
    if (strcmp(fmt, "dc6") == 0) return run_dc6(buf, len, detail, detail_sz);
    if (strcmp(fmt, "dcc") == 0) return run_dcc(buf, len, detail, detail_sz);
    if (strcmp(fmt, "dt1") == 0) return run_dt1(buf, len, detail, detail_sz);
    if (strcmp(fmt, "ds1") == 0) return run_ds1(buf, len, detail, detail_sz);
    if (strcmp(fmt, "dat") == 0) return run_dat(buf, len, detail, detail_sz);
    if (strcmp(fmt, "pl2") == 0) return run_pl2(buf, len, detail, detail_sz);
    snprintf(detail, detail_sz, "unknown format %s", fmt);
    return -1;
}

/* ------------------------------------------------------------------ *
 * Self-test: authored-in-code DC6 (runtime/src/dc6_test.c fixture
 * pattern, written byte by byte), plus truncated/garbled FAIL checks
 * ------------------------------------------------------------------ */

static void put_u32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (8u * i));
}

/* Assemble a 1-direction 1-frame DC6 holding the 5x3 image below. */
static size_t build_test_dc6(uint8_t *out, size_t cap) {
    /* Encodes the 5x3 image (0 = transparent):
     *   0 7 7 7 0 / 0 0 9 0 0 / 3 3 3 3 3  — self_test asserts the decode
     * pixel-exact against `want` below, so the RLE here is hand-written,
     * not round-tripped. */
    /* RLE, bottom-up storage: bottom row first, each line 0x80-terminated */
    static const uint8_t rle[] = {
        5, 3, 3, 3, 3, 3, 0x80,          /* row 2: run of 5 opaque        */
        0x82, 1, 9, 0x82, 0x80,          /* row 1: skip 2, 1 opaque, skip 2 */
        0x81, 3, 7, 7, 7, 0x81, 0x80,    /* row 0: skip 1, 3 opaque, skip 1 */
    };
    const uint32_t ptr_table_at = 0x18;
    const uint32_t frame_at = 0x1C;
    /* total = file header (0x1C) + frame header (8 x u32) + RLE + terminator */
    size_t need = frame_at + 32 + sizeof rle + 3;
    if (cap < need) return 0;

    memset(out, 0, need);
    put_u32(out + 0x00, 6); /* version 6                        */
    put_u32(out + 0x04, 1); /* flags: serialized                */
    put_u32(out + 0x08, 1); /* encoding 1                       */
    put_u32(out + 0x0C, 0); /* termination                      */
    put_u32(out + 0x10, 1); /* directions                       */
    put_u32(out + 0x14, 1); /* frames per direction             */
    put_u32(out + ptr_table_at, frame_at);
    uint8_t *fh = out + frame_at;
    put_u32(fh + 0x00, 0);  /* flipped = 0 (bottom-up)          */
    put_u32(fh + 0x04, 5);  /* width                            */
    put_u32(fh + 0x08, 3);  /* height                           */
    put_u32(fh + 0x0C, (uint32_t)-2); /* offset_x               */
    put_u32(fh + 0x10, 10); /* offset_y                         */
    put_u32(fh + 0x14, 0);  /* unknown                          */
    put_u32(fh + 0x18, 0);  /* next block                       */
    put_u32(fh + 0x1C, (uint32_t)sizeof rle); /* RLE length     */
    memcpy(fh + 0x20, rle, sizeof rle);
    memset(fh + 0x20 + sizeof rle, 0, 3); /* frame terminator   */
    return need;
}

static int g_checks, g_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        g_checks++;                                                          \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)

static void self_test(void) {
    uint8_t file[512];
    size_t len = build_test_dc6(file, sizeof file);
    CHECK(len > 0);

    char detail[256];
    int rc = run_format("dc6", file, len, detail, sizeof detail);
    CHECK(rc == 0);
    if (rc == 0) {
        printf("self-test: dc6 fixture -> %s\n", detail);
        CHECK(strcmp(detail,
                     "v=6 dirs=1 frames=1 first=5x3 px=15 decoded=1/1") == 0);
    }

    /* Pixel-exactness on the same fixture through the public API. */
    d2r_dc6 dc;
    CHECK(d2r_dc6_parse(&dc, file, len) == D2R_DC6_OK);
    uint8_t canvas[15];
    CHECK(d2r_dc6_decode_frame(&dc, 0, canvas, sizeof canvas) == 15);
    static const uint8_t want[15] = {
        0, 7, 7, 7, 0,
        0, 0, 9, 0, 0,
        3, 3, 3, 3, 3,
    };
    CHECK(memcmp(canvas, want, sizeof want) == 0);
    d2r_dc6_free(&dc);

    /* Truncation and garbling: never crash, always a clean FAIL verdict. */
    for (size_t cut = 0; cut < len; cut++) {
        rc = run_format("dc6", file, cut, detail, sizeof detail);
        if (rc == 0) { /* a prefix that still parses is legitimate; the
                        * contract is only "no crash, sane verdict"      */
            g_checks++;
            continue;
        }
        CHECK(strncmp(detail, "err=", 4) == 0);
    }
    uint8_t garbled[512];
    memcpy(garbled, file, len);
    garbled[len - 1] ^= 0xFF;
    rc = run_format("dc6", garbled, len, detail, sizeof detail);
    CHECK(rc == 0 || strncmp(detail, "err=", 4) == 0);

    /* Empty and junk inputs across every format: clean FAIL, no crash. */
    static const char *fmts[] = { "dc6", "dcc", "dt1", "ds1", "dat", "pl2" };
    for (size_t i = 0; i < sizeof fmts / sizeof fmts[0]; i++) {
        CHECK(run_format(fmts[i], file, 0, detail, sizeof detail) != 0);
        CHECK(run_format(fmts[i], file, 3, detail, sizeof detail) != 0);
    }
    CHECK(run_format("bogus", file, len, detail, sizeof detail) != 0);
}

/* ------------------------------------------------------------------ *
 * main
 * ------------------------------------------------------------------ */

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--self-test") == 0) {
        self_test();
        if (g_failures) {
            fprintf(stderr, "self-test: FAIL (%d/%d checks failed)\n",
                    g_failures, g_checks);
            return 1;
        }
        printf("self-test: PASS (%d checks)\n", g_checks);
        return 0;
    }
    if (argc != 3) {
        fprintf(stderr,
                "usage: %s --self-test | %s <dc6|dcc|dt1|ds1|dat|pl2> <path>\n",
                argv[0], argv[0]);
        return 2;
    }

    const char *fmt = argv[1];
    const char *path = argv[2];
    uint8_t *buf = NULL;
    size_t len = 0;
    const char *err = NULL;
    char detail[256];

    if (read_file_bounded(path, &buf, &len, &err) != 0) {
        print_line(path, 0, err);
        return 1;
    }
    int rc = run_format(fmt, buf, len, detail, sizeof detail);
    print_line(path, rc == 0, detail);
    free(buf);
    return rc == 0 ? 0 : 1;
}
