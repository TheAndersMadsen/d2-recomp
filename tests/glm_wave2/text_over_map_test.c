/* text_over_map_test.c — REAL string-TBL text drawn ONTO the REAL
 * composed town render (wave 44 glm2-text-over-map).
 *
 * Wave-44 lane-test convention (docs/fleet/outbox/glm2-town-palette-check.md):
 * lives under tests/glm_wave2/, NOT under the `make runtime` wildcard.
 * Build & run directly with the full render+text link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/text_over_map_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
 *     runtime/src/tbl.c runtime/src/font_tbl.c runtime/src/dc6.c \
 *     runtime/src/font_raster.c runtime/src/address_space.c \
 *     runtime/src/user32_text_adapters.c runtime/src/user32shim.c \
 *     runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *     runtime/src/pe_image.c
 *   ./out [authored-ppm-outdir]
 *
 * Real-smoke variant (explicit; SKIPs when the READ-ONLY staging is
 * absent; PPMs under build/ only — never any Blizzard bytes in git):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat|-> <ACT1/Pal.PL2|-> \
 *        <ENG/string.tbl> <font-staging-root> <floor.dt1> <fence.dt1> \
 *        <objects.dt1> <trees.dt1>
 *
 *   <font-staging-root> is the font-real-pair staging root (contains
 *   data/local/font/latin/font{16,24,30,42}.{tbl,DC6}).
 *
 * THIS lane composites the two proven halves of the wave-44 evidence:
 *   * map_compose/town_palette_check: real townE1.ds1 + 4 TOWN DT1s ->
 *     the 1616x968 indexed town surface (pin a700482d).
 *   * font_real_render: real ENG string.tbl strings x real Latin font
 *     pairs through tbl -> font_tbl -> dc6 -> font_raster -> DrawTextA.
 * and lands the TEXT ON THE MAP PIXELS, verified per pixel at known
 * pen positions.
 *
 * CONTRACT UNDER TEST (stated, then asserted — no wishful semantics):
 *  - d2r_font_raster_text over a map surface = the baseline town with
 *    each glyph's WHOLE decoded DC6 frame painted top-aligned at the
 *    pen, advance = record width, index-0 transparent (map pixels
 *    survive transparent glyph pixels and show THROUGH every glyph
 *    hole), raster-clipped at the surface edge. The test recomposes
 *    that expectation by hand (explicit frame decodes + its own paint
 *    loop) and memcmps the WHOLE surface; per-glyph pixel checks then
 *    read the written PPM back and verify every pixel of every glyph
 *    rect == frame-pixel-or-baseline, and every pixel OUTSIDE the
 *    glyph rects == the untouched town.
 *  - MISS row behavior over map pixels (font-real-render semantics):
 *    SKIP == the miss-deleted composition; STOP == the prefix
 *    composition (0x100 is absent from every 256-glyph stock font).
 *  - The guest DrawTextA body (d2r_user32_text_draw_text_a, real
 *    d2r arena, rect == pen->surface corner) is FNV-identical to the
 *    font_raster render at the same pen and returns the font header
 *    height (single line).
 *
 * Cross-lane pins (regression guards over deterministic bytes):
 *   town index FNV 0xa700482d == MAP_COMPOSE.md / town_palette pin;
 *   town RGB FNV 0xdb0743e9 == town_palette smoke (pal.dat == PL2 base);
 *   per-font frame-decode FNV-1a-64 == FONT_REAL_PAIR.md run-001;
 *   selected records 3404/3345/777/713 == font_real_render selection.
 *
 * Honesty: strings, fonts, map and palette are the game's own bytes;
 * the RENDERER is ours. Pixel truth here is intra-pipeline (render ==
 * hand-compose of independently decoded frames + PPM read-back) plus
 * cross-lane pin agreement — pixel truth vs the ORIGINAL renderer is
 * the render-lane comparison, not claimed here.
 */

#include "d2r/map_compose.h"
#include "d2r/raster.h"
#include "d2r/d2pal.h"
#include "d2r/tbl.h"
#include "d2r/font_tbl.h"
#include "d2r/dc6.h"
#include "d2r/font_raster.h"
#include "d2r/user32_text_adapters.h"
#include "d2r/address_space.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (CHECK + vec + byte-exact DT1/DS1/font/DC6
 * fixture encoders, per dt1_test / map_compose_test /
 * town_palette_check_test conventions; standalone TU)
 * ------------------------------------------------------------------ */

static int g_checks = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        g_checks++;                                                     \
        if (!(cond)) {                                                  \
            fprintf(stderr, "check %d FAILED: %s (%s:%d)\n", g_checks,  \
                    #cond, __FILE__, __LINE__);                         \
            exit(1);                                                    \
        }                                                               \
    } while (0)

typedef struct { uint8_t *buf; size_t len, cap; } vec;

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

static void put_i16(uint8_t *p, int x) {
    uint16_t u = (uint16_t)(int16_t)x;
    p[0] = (uint8_t)(u & 0xFF);
    p[1] = (uint8_t)(u >> 8);
}

static void vec_u32(vec *v, uint32_t x) {
    uint8_t b[4];
    put_u32(b, x);
    vec_put(v, b, sizeof b);
}

static void vec_i32(vec *v, int32_t x) { vec_u32(v, (uint32_t)x); }

static void vec_zero(vec *v, size_t n) {
    uint8_t zeros[64] = { 0 };
    while (n) {
        size_t k = n < sizeof zeros ? n : sizeof zeros;
        vec_put(v, zeros, k);
        n -= k;
    }
}

static void vec_free(vec *v) { free(v->buf); v->buf = NULL; v->len = v->cap = 0; }

/* FNV-1a 32-bit (surface/file evidence hash, town_palette convention). */
static uint32_t fnv1a_seed(const uint8_t *p, size_t n, uint32_t h) {
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    return fnv1a_seed(p, n, 2166136261u);
}

/* Expected write_ppm() file hash: header bytes chained into payload. */
static uint32_t ppm_file_fnv(uint32_t w, uint32_t h, const uint8_t *rgb3) {
    char hdr[40];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", w, h);
    return fnv1a_seed(rgb3, (size_t)w * h * 3u,
                      fnv1a((const uint8_t *)hdr, (size_t)hl));
}

/* FNV-1a 64-bit chained over decoded frame pixels (font_real_render /
 * FONT_REAL_PAIR pin convention). */
static uint64_t fnv1a64(const uint8_t *p, size_t n, uint64_t h) {
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

/* ---- byte-exact DT1 fixture encoder (town_palette_check copy) ----- */

typedef struct { int16_t x, y; int16_t format; const uint8_t *data; uint32_t len; } test_block;
typedef struct { int32_t orientation, height, width, type, style, sequence;
                 const test_block *blocks; uint32_t nblocks; } test_tile;

static void build_dt1(vec *out, const test_tile *tiles, uint32_t ntiles) {
    vec_u32(out, 7);
    vec_u32(out, 6);
    vec_zero(out, 260);
    vec_u32(out, ntiles);
    vec_u32(out, 0x118);
    vec_zero(out, 4);
    if (out->len != 0x118) { fprintf(stderr, "fixture dt1 header\n"); exit(1); }

    const uint32_t tile_headers_at = (uint32_t)out->len;
    for (uint32_t i = 0; i < ntiles; i++) {
        const test_tile *t = &tiles[i];
        vec_u32(out, (uint32_t)t->orientation);
        uint8_t rh[4] = { 0, 0, 0, 0 };
        vec_put(out, rh, 4);
        vec_u32(out, (uint32_t)t->height);
        vec_u32(out, (uint32_t)t->width);
        vec_u32(out, 0);
        vec_u32(out, (uint32_t)t->type);
        vec_u32(out, (uint32_t)t->style);
        vec_u32(out, (uint32_t)t->sequence);
        vec_u32(out, 0);
        vec_u32(out, 0);
        vec_zero(out, 25);
        vec_zero(out, 7);
        vec_u32(out, 0); /* blockHeaderPointer, patched below            */
        vec_u32(out, 0);
        vec_u32(out, t->nblocks);
        vec_zero(out, 12);
    }
    const uint32_t block_headers_at = (uint32_t)out->len;
    uint32_t blocks_before = 0;
    uint32_t *tile_bh = (uint32_t *)calloc(ntiles, 4);
    for (uint32_t i = 0; i < ntiles; i++) {
        tile_bh[i] = block_headers_at + blocks_before * 20u;
        put_u32(out->buf + tile_headers_at + i * 96u + 72u, tile_bh[i]);
        blocks_before += tiles[i].nblocks;
    }
    for (uint32_t i = 0; i < ntiles; i++) {
        for (uint32_t b = 0; b < tiles[i].nblocks; b++) {
            const test_block *bl = &tiles[i].blocks[b];
            uint8_t h[20];
            put_i16(h + 0, bl->x);
            put_i16(h + 2, bl->y);
            h[4] = 0; h[5] = 0;
            h[6] = 32; h[7] = 32;
            put_i16(h + 8, bl->format);
            put_u32(h + 10, bl->len);
            h[14] = 0; h[15] = 0;
            put_u32(h + 16, 0);
            vec_put(out, h, 20);
        }
    }
    const uint32_t payload_at = (uint32_t)out->len;
    uint32_t prefix = 0;
    for (uint32_t i = 0; i < ntiles; i++) {
        uint32_t tile_prefix = 0;
        for (uint32_t b = 0; b < tiles[i].nblocks; b++) {
            put_u32(out->buf + tile_bh[i] + tile_prefix * 20u + 16u,
                    (payload_at - tile_bh[i]) + prefix);
            tile_prefix++;
            prefix += tiles[i].blocks[b].len;
            vec_put(out, tiles[i].blocks[b].data, tiles[i].blocks[b].len);
        }
    }
    free(tile_bh);
}

/* v18 DS1 with the exact stream layout the parser expects. */
static void build_ds1(vec *f, uint32_t w, uint32_t h,
                      const uint32_t *wall_words, const uint32_t *orient_words,
                      uint32_t nwalls,
                      const uint32_t *floor_words, uint32_t nfloors,
                      const uint32_t *shadow_words) {
    size_t cells = (size_t)w * h;
    vec_i32(f, 18);
    vec_i32(f, (int32_t)w - 1);
    vec_i32(f, (int32_t)h - 1);
    vec_i32(f, 0);      /* act                                        */
    vec_i32(f, 0);      /* substitution type 0: no subst stream        */
    vec_i32(f, 0);      /* file count                                 */
    vec_i32(f, (int32_t)nwalls);
    vec_i32(f, (int32_t)nfloors);
    for (uint32_t s = 0; s < nwalls; s++) {
        for (size_t k = 0; k < cells; k++)
            vec_u32(f, wall_words[s * cells + k]);
        for (size_t k = 0; k < cells; k++)
            vec_u32(f, orient_words[s * cells + k]);
    }
    for (uint32_t s = 0; s < nfloors; s++)
        for (size_t k = 0; k < cells; k++) vec_u32(f, floor_words[s * cells + k]);
    for (size_t k = 0; k < cells; k++) vec_u32(f, shadow_words[k]);
    vec_i32(f, 0);      /* object count; v18 npc count absent -> 0    */
}

static uint32_t word(uint32_t prop1, uint32_t seq, uint32_t style,
                     uint32_t hidden) {
    return prop1 | (seq << 8) | (style << 20) | (hidden << 31);
}

/* ---- authored font fixture encoders (font_real_render layout) -----
 * Header: "Woo!" + u16 version(1) — its low byte IS the signature's
 * 0x01 — + u32 locale + u8 height + u8 width; then 14-byte records. */

static void build_font_tbl(vec *out, uint8_t height, uint8_t width,
                           const uint16_t *codes, const uint8_t *adv,
                           const uint8_t *gh, uint32_t n) {
    uint8_t hdr[6] = { 0x01, 0x00,               /* u16 version = 1     */
                       0x00, 0x00, 0x00, 0x01 }; /* u32 locale LE      */
    vec_put(out, "Woo!", 4);
    vec_put(out, hdr, 6);
    out->buf[out->len++] = height;
    out->buf[out->len++] = width;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t r[14] = { 0 };
        r[0] = (uint8_t)(codes[i] & 0xFF);
        r[1] = (uint8_t)(codes[i] >> 8);
        r[3] = adv[i];
        r[4] = gh[i];
        r[5] = 1;                            /* present                 */
        r[8] = (uint8_t)i;                   /* frame == record         */
        vec_put(out, r, 14);
    }
}

static void rle_row(vec *out, const uint8_t *row, uint32_t w) {
    uint32_t x = 0;
    while (x < w) {
        uint32_t run = 1;
        while (x + run < w && run < 127 &&
               (row[x] == 0) == (row[x + run] == 0))
            run++;
        if (row[x] == 0) {
            uint8_t b = (uint8_t)(0x80u | run);
            vec_put(out, &b, 1);
        } else {
            uint8_t b = (uint8_t)run;
            vec_put(out, &b, 1);
            vec_put(out, row + x, run);
        }
        x += run;
    }
    uint8_t eol = 0x80;
    vec_put(out, &eol, 1);
}

static void build_dc6(vec *out, const uint8_t **px, const uint32_t *fw,
                      const uint32_t *fh, uint32_t nframes) {
    vec_i32(out, 6);
    vec_i32(out, 1);
    vec_i32(out, 1);
    vec_i32(out, 0);
    vec_i32(out, 1);
    vec_i32(out, (int32_t)nframes);
    size_t ptr_at = out->len;
    vec_zero(out, 4u * nframes);
    size_t offs[8];
    for (uint32_t i = 0; i < nframes; i++) {
        offs[i] = out->len;
        vec_u32(out, 0);                     /* flipped = 0             */
        vec_u32(out, fw[i]);
        vec_u32(out, fh[i]);
        vec_u32(out, 0);
        vec_u32(out, 0);
        vec_u32(out, 0);
        vec_u32(out, 0);
        size_t len_at = out->len;
        vec_u32(out, 0);                     /* rle length, patched     */
        size_t rle_at = out->len;
        for (uint32_t y = 0; y < fh[i]; y++) /* not flipped: bottom-up  */
            rle_row(out, px[i] + (fh[i] - 1u - y) * fw[i], fw[i]);
        put_u32(out->buf + len_at, (uint32_t)(out->len - rle_at));
        uint8_t tail[3] = { 0, 0, 0 };
        vec_put(out, tail, 3);
    }
    for (uint32_t i = 0; i < nframes; i++)
        put_u32(out->buf + ptr_at + 4u * i, (uint32_t)offs[i]);
}

/* ------------------------------------------------------------------ *
 * The shared truth model: recompose d2r_font_raster_text by hand —
 * baseline + whole decoded frames top-aligned at the pen, advance =
 * record width, index 0 transparent, raster clip, miss policy
 * (SKIP: nothing + advance 0; STOP: string ends). This is the
 * font_raster contract re-derived in this file, over EXPLICIT
 * d2r_dc6_decode_frame calls, so the memcmp below is a real check.
 * Returns the advance sum; optional outs mirror the metrics struct.
 * ------------------------------------------------------------------ */

static long paint_text(uint8_t *dst, const uint8_t *baseline,
                       uint32_t W, uint32_t H,
                       const d2r_font_tbl *font, const d2r_dc6 *sheet,
                       const uint16_t *codes, size_t n,
                       int32_t pen_x, int32_t pen_y,
                       uint8_t miss_policy,
                       uint8_t *scratch, size_t scratch_len,
                       long *cells_out, long *misses_out, long *height_out) {
    memcpy(dst, baseline, (size_t)W * H);
    long pen = pen_x, cells = 0, misses = 0, height = 0, width = 0;
    for (size_t k = 0; k < n; k++) {
        d2r_font_glyph g;
        if (d2r_font_tbl_lookup(font, codes[k], &g) != D2R_FONT_TBL_OK ||
            g.present != 1 || g.frame >= sheet->frame_count) {
            misses++;
            if (miss_policy == D2R_FONT_RASTER_MISS_STOP) break;
            continue;                        /* SKIP: advance 0         */
        }
        const uint32_t fw = sheet->frames[g.frame].width;
        const uint32_t fh = sheet->frames[g.frame].height;
        CHECK(d2r_dc6_decode_frame(sheet, g.frame, scratch,
                                   scratch_len) == (long)(fw * fh));
        for (uint32_t yy = 0; yy < fh; yy++) {
            for (uint32_t xx = 0; xx < fw; xx++) {
                uint8_t idx = scratch[yy * fw + xx];
                if (idx == 0) continue;      /* transparent: map shows  */
                int64_t X = (int64_t)pen + (int64_t)xx;
                int64_t Y = (int64_t)pen_y + (int64_t)yy;
                if (X < 0 || Y < 0 || X >= (int64_t)W || Y >= (int64_t)H)
                    continue;                /* raster clip             */
                dst[(size_t)Y * W + (size_t)X] = idx;
            }
        }
        pen += g.width;
        width += g.width;
        cells++;
        if ((long)fh > height) height = (long)fh;
    }
    if (cells_out) *cells_out = cells;
    if (misses_out) *misses_out = misses;
    if (height_out) *height_out = height;
    return width;
}

/* PPM writers + reader (grayscale-identity and RGB P6). */

static int write_ppm(const char *path, const uint8_t *rgb3,
                     uint32_t w, uint32_t h, uint32_t *file_fnv) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    char hdr[40];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", w, h);
    fprintf(f, "%s", hdr);
    uint32_t fnv = 2166136261u;
    for (int i = 0; i < hl; i++) {
        fnv ^= (uint8_t)hdr[i];
        fnv *= 16777619u;
    }
    uint8_t row[4096 * 3];
    for (uint32_t y = 0; y < h; y++) {
        memcpy(row, rgb3 + (size_t)y * w * 3u, (size_t)w * 3u);
        size_t bytes = (size_t)w * 3;
        if (fwrite(row, 1, bytes, f) != bytes) { fclose(f); return -1; }
        for (size_t i = 0; i < bytes; i++) {
            fnv ^= row[i];
            fnv *= 16777619u;
        }
    }
    if (fclose(f) != 0) return -1;
    *file_fnv = fnv;
    return 0;
}

/* index surface -> grayscale-identity PPM bytes (i,i,i)             */
static uint8_t *index_to_rgb3(const uint8_t *idx, size_t npix) {
    uint8_t *p = (uint8_t *)malloc(npix * 3u);
    if (!p) return NULL;
    for (size_t i = 0; i < npix; i++) {
        p[i * 3u + 0] = idx[i];
        p[i * 3u + 1] = idx[i];
        p[i * 3u + 2] = idx[i];
    }
    return p;
}

/* packed RGB32 -> interleaved PPM bytes                             */
static uint8_t *rgb32_to_rgb3(const uint32_t *rgb32, size_t npix) {
    uint8_t *p = (uint8_t *)malloc(npix * 3u);
    if (!p) return NULL;
    for (size_t i = 0; i < npix; i++) {
        p[i * 3u + 0] = d2r_rgba_r(rgb32[i]);
        p[i * 3u + 1] = d2r_rgba_g(rgb32[i]);
        p[i * 3u + 2] = d2r_rgba_b(rgb32[i]);
    }
    return p;
}

/* Read a P6 PPM written above back to one interleaved channel. */
static uint8_t *read_ppm_channel(const char *path, uint32_t *w, uint32_t *h,
                                 int channel) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char line[64];
    if (!fgets(line, sizeof line, f) || strcmp(line, "P6\n") != 0) {
        fclose(f);
        return NULL;
    }
    if (!fgets(line, sizeof line, f)) { fclose(f); return NULL; }
    unsigned pw = 0, ph = 0;
    if (sscanf(line, "%u %u", &pw, &ph) != 2) { fclose(f); return NULL; }
    *w = pw;
    *h = ph;
    if (!fgets(line, sizeof line, f) || strcmp(line, "255\n") != 0) {
        fclose(f);
        return NULL;
    }
    size_t npix = (size_t)*w * *h;
    uint8_t *payload = (uint8_t *)malloc(npix * 3u);
    uint8_t *out = (uint8_t *)malloc(npix ? npix : 1);
    if (!payload || !out ||
        fread(payload, 1, npix * 3u, f) != npix * 3u) {
        free(payload);
        free(out);
        fclose(f);
        return NULL;
    }
    fclose(f);
    for (size_t i = 0; i < npix; i++) out[i] = payload[i * 3u + (size_t)channel];
    free(payload);
    return out;
}

/* ------------------------------------------------------------------ *
 * 1. AUTHORED tier: text over an authored composed tile surface.
 * One 1x1 DS1 floor cell (floor-A pattern: 9 ink px at known spots)
 * through the real map_compose; two-glyph authored font; "AB" at a
 * pen chosen so six glyph pixels land ON map ink and one transparent
 * glyph pixel sits ON map ink (the map must show through it).
 * ------------------------------------------------------------------ */

static const uint8_t rle_floor_a[] = {
    0x02, 0x03, 0x11, 0x12, 0x13,   /* row 0: x2..4                  */
    0x00, 0x00,                     /* row advance                   */
    0x00, 0x03, 0x21, 0x22, 0x23,   /* row 1: x0..2                  */
    0x00, 0x00,                     /* row advance                   */
    0x1D, 0x03, 0x31, 0x32, 0x33,   /* row 2: x29..31                */
};
static const test_block fb_blocks[] = { { 0, 0, 0, rle_floor_a,
                                          sizeof rle_floor_a } };
static const test_tile k_floor = { 0, -32, 160, 0, 0, 0, fb_blocks, 1 };

#define AW 64u /* authored surface */
#define AH 32u

/* 'A': advance 3, frame 3x2, row1 middle transparent. 'B': advance 2,
 * frame 2x2 solid. Ink indices 0x81..0x95 never collide with the
 * tile's 0x11..0x33 or the zero background. */
static const uint8_t frame_a[6] = { 0x91, 0x92, 0x93, 0x94, 0x00, 0x95 };
static const uint8_t frame_b[4] = { 0x81, 0x82, 0x83, 0x84 };

/* Authored-tier pins (run-001, gcc == clang). */
#define PIN_AUTH_BASE 0x18f35459u /* composed 1x1 town index FNV      */
#define PIN_AUTH_TEXT 0xe02a29e0u /* the same town with "AB" on it    */

#define PEN_AX 1
#define PEN_AY 0

static void test_authored(const char *outdir) {
    /* composed 1x1 town: floor A only                                */
    const uint32_t floor_words[1] = { word(0, 0, 0, 0) };
    const uint32_t shadow_words[1] = { word(0, 0, 0, 0) };
    vec g = { NULL, 0, 0 };
    build_ds1(&g, 1, 1, NULL, NULL, 0, floor_words, 1, shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);
    vec f = { NULL, 0, 0 };
    build_dt1(&f, &k_floor, 1);
    d2r_dt1 dt1;
    CHECK(d2r_dt1_parse(&dt1, f.buf, f.len) == D2R_DT1_OK);

    uint8_t *base = (uint8_t *)calloc(AW, AH); /* pristine baseline   */
    uint8_t *work = (uint8_t *)malloc((size_t)AW * AH);
    uint8_t *exp = (uint8_t *)malloc((size_t)AW * AH);
    d2r_surface s;
    s.w = AW; s.h = AH; s.pitch = AW; s.indices = base;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    long n = d2r_map_compose(&map, &dt1, &s, (size_t)AW * AH, &o, NULL);
    CHECK(n == 9); /* floor-A ink: 3+3+3                              */
    /* baseline facts (compose's surface IS the pristine baseline)    */
    CHECK(base[0 * AW + 2] == 0x11 && base[0 * AW + 3] == 0x12 &&
          base[0 * AW + 4] == 0x13);
    CHECK(base[1 * AW + 0] == 0x21 && base[1 * AW + 1] == 0x22 &&
          base[1 * AW + 2] == 0x23);
    CHECK(base[2 * AW + 29] == 0x31 && base[2 * AW + 30] == 0x32 &&
          base[2 * AW + 31] == 0x33);
    uint32_t base_fnv = fnv1a(base, (size_t)AW * AH);
    CHECK(base_fnv == PIN_AUTH_BASE);

    /* authored font pair                                             */
    const uint16_t codes[2] = { 0x41, 0x42 };
    const uint8_t adv[2] = { 3, 2 };
    const uint8_t gh[2] = { 2, 2 };
    vec t = { NULL, 0, 0 };
    build_font_tbl(&t, 2, 3, codes, adv, gh, 2);
    const uint8_t *frames_px[2] = { frame_a, frame_b };
    const uint32_t fw[2] = { 3, 2 }, fh[2] = { 2, 2 };
    vec d = { NULL, 0, 0 };
    build_dc6(&d, frames_px, fw, fh, 2);
    d2r_font_tbl font;
    d2r_dc6 sheet;
    CHECK(d2r_font_tbl_open(&font, t.buf, t.len) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&sheet, d.buf, d.len) == D2R_DC6_OK);

    uint8_t scratch[64];
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, sizeof scratch);
    d2r_font_raster_metrics mm;

    /* renders composite onto `work`; the surface follows it          */
    s.indices = work;

    /* "AB" at (1,0): six opaque px over map ink, one transparent px
     * over map ink                                                   */
    const uint16_t ab[2] = { 0x41, 0x42 };
    memcpy(work, base, (size_t)AW * AH);
    CHECK(d2r_font_raster_text(&s, (size_t)AW * AH, &font, &sheet, ab, 2,
                               PEN_AX, PEN_AY, &ro, &mm) ==
          D2R_FONT_RASTER_OK);
    CHECK(mm.cells == 2 && mm.misses == 0);
    CHECK(mm.width == 5 && mm.height == 2);
    long cells = 0, misses = 0, height = 0;
    CHECK(paint_text(exp, base, AW, AH, &font, &sheet, ab, 2,
                     PEN_AX, PEN_AY, D2R_FONT_RASTER_MISS_SKIP,
                     scratch, sizeof scratch, &cells, &misses,
                     &height) == 5);
    CHECK(cells == 2 && misses == 0 && height == 2);
    CHECK(memcmp(work, exp, (size_t)AW * AH) == 0);

    /* the hand-derived pixel facts                                   */
    CHECK(work[0 * AW + 1] == 0x91);       /* glyph px over background */
    CHECK(work[0 * AW + 2] == 0x92);       /* glyph OVER map ink 0x11  */
    CHECK(work[0 * AW + 3] == 0x93);       /* glyph OVER map ink 0x12  */
    CHECK(work[1 * AW + 1] == 0x94);       /* glyph OVER map ink 0x21  */
    CHECK(work[1 * AW + 2] == 0x23);       /* transparent: map SHOWS   */
    CHECK(work[1 * AW + 3] == 0x95);       /* glyph OVER map ink 0x23  */
    CHECK(work[0 * AW + 4] == 0x81);       /* 'B' OVER map ink 0x13    */
    CHECK(work[2 * AW + 29] == 0x31);      /* far map ink untouched    */
    CHECK(work[1 * AW + 0] == 0x21);       /* map ink left of 'A' kept */

    uint32_t text_fnv = fnv1a(work, (size_t)AW * AH);
    CHECK(text_fnv != base_fnv);
    CHECK(text_fnv == PIN_AUTH_TEXT);
    CHECK(fnv1a(exp, (size_t)AW * AH) == text_fnv);

    /* miss rows over map pixels: 0x43 is absent from the font        */
    const uint16_t amiss_b[3] = { 0x41, 0x43, 0x42 };
    ro.miss_policy = D2R_FONT_RASTER_MISS_SKIP;
    memcpy(work, base, (size_t)AW * AH);
    CHECK(d2r_font_raster_text(&s, (size_t)AW * AH, &font, &sheet,
                               amiss_b, 3, PEN_AX, PEN_AY, &ro, &mm) ==
          D2R_FONT_RASTER_OK);
    /* SKIP draws nothing, advances 0: byte-identical to "AB"         */
    CHECK(memcmp(work, exp, (size_t)AW * AH) == 0);
    CHECK(mm.cells == 2 && mm.misses == 1 && mm.width == 5);
    ro.miss_policy = D2R_FONT_RASTER_MISS_STOP;
    memcpy(work, base, (size_t)AW * AH);
    CHECK(d2r_font_raster_text(&s, (size_t)AW * AH, &font, &sheet,
                               amiss_b, 3, PEN_AX, PEN_AY, &ro, &mm) ==
          D2R_FONT_RASTER_OK);
    /* STOP == the "A" prefix                                         */
    long w2 = paint_text(exp, base, AW, AH, &font, &sheet, ab, 1,
                         PEN_AX, PEN_AY, D2R_FONT_RASTER_MISS_SKIP,
                         scratch, sizeof scratch, &cells, &misses, &height);
    CHECK(w2 == 3 && cells == 1);
    CHECK(memcmp(work, exp, (size_t)AW * AH) == 0);
    CHECK(mm.cells == 1 && mm.misses == 1 && mm.width == 3);

    /* PPM round-trip (opt-in outdir): re-render "AB", write, read
     * back, per-pixel                                                */
    ro.miss_policy = D2R_FONT_RASTER_MISS_SKIP;
    memcpy(work, base, (size_t)AW * AH);
    CHECK(d2r_font_raster_text(&s, (size_t)AW * AH, &font, &sheet, ab, 2,
                               PEN_AX, PEN_AY, &ro, &mm) ==
          D2R_FONT_RASTER_OK);
    if (outdir) {
        char path[512];
        CHECK(snprintf(path, sizeof path, "%s/text_over_map_authored.ppm",
                       outdir) < (int)sizeof path);
        uint8_t *rgb3 = index_to_rgb3(work, (size_t)AW * AH);
        CHECK(rgb3 != NULL);
        uint32_t ppm_fnv = 0;
        CHECK(write_ppm(path, rgb3, AW, AH, &ppm_fnv) == 0);
        CHECK(ppm_fnv == ppm_file_fnv(AW, AH, rgb3));
        uint32_t rw = 0, rh = 0;
        uint8_t *back = read_ppm_channel(path, &rw, &rh, 0);
        CHECK(back != NULL && rw == AW && rh == AH);
        CHECK(memcmp(back, work, (size_t)AW * AH) == 0);
        free(back);
        free(rgb3);
        printf("text_over_map: authored ppm round-trip OK\n");
    }
    printf("text_over_map: authored tier pinned (map+text FNV %08x, "
           "baseline %08x, transparent-over-ink fact)\n",
           text_fnv, base_fnv);

    free(exp);
    free(work);
    free(base);
    d2r_dc6_free(&sheet);
    d2r_dt1_free(&dt1);
    d2r_ds1_free(&map);
    vec_free(&f);
    vec_free(&d);
    vec_free(&t);
    vec_free(&g);
}

/* ------------------------------------------------------------------ *
 * 2. REAL tier (opt-in): real strings x real fonts ON the real town.
 * ------------------------------------------------------------------ */

#define TW 1616u
#define TH 968u
#define TOWN_VIEW_X (-672)
#define TOWN_VIEW_Y (-64)

/* FONT_REAL_PAIR.md run-001 frame-decode pins (FNV-1a-64 chained). */
static const char *const k_font_names[4] = {
    "font16", "font24", "font30", "font42"
};
static const uint8_t k_font_height[4] = { 10, 15, 19, 27 };
static const uint32_t k_font_cell[4][2] = {
    { 14, 16 }, { 22, 26 }, { 29, 30 }, { 39, 41 }
};
static const char *const k_frame_pins[4] = {
    "6bf39c0a0a9010ff", "0a4dc08e9faf646c",
    "4bf11c191b5e0409", "8b06d1bf41843758"
};
/* font_real_render selection pins: first printable-ASCII record per
 * length 1..4 in d2r_tbl_at iteration order (ENG string.tbl). */
static const uint32_t k_sel_record[4] = { 3404, 3345, 777, 713 };
/* This lane's placement pins (run-001, gcc == clang): rendered-town
 * index FNV-1a-32 for each (font, string length) asis placement at
 * the pens below — text over the a700482d town. */
static const uint32_t k_place_pins[4][4] = {
    { 0x103aa0d3u, 0x791b2e0du, 0xb201a190u, 0x932b3d35u },
    { 0x55b7a461u, 0x9b42fa77u, 0x7199e43fu, 0xe68cc427u },
    { 0x982085e3u, 0x06ef530bu, 0x3e6351ecu, 0xca8ccd49u },
    { 0xb2e026c9u, 0x3470c059u, 0x0a4eb697u, 0x3395999du },
};
/* font16 miss-row pins: [L][0]=SKIP (miss deleted), [L][1]=STOP
 * (prefix); lengths 1..4 (len-1: both render nothing == the town). */
static const uint32_t k_miss_pins[4][2] = {
    { 0xa700482du, 0xa700482du },
    { 0x9801cebbu, 0x9801cebbu },
    { 0xe13e110eu, 0x907ad3f5u },
    { 0x7e1632d8u, 0x0bbcf240u },
};
/* font42 L4 edge-clip placement at (1560,640). */
#define PIN_CLIP 0x89ee6450u /* pinned run-001; CHECKed below        */
/* showcase frame (4 strings x font16 on one town) + ACT1 palette. */
#define PIN_SHOW_INDEX 0x97baee6eu
#define PIN_SHOW_RGB   0x9a72b2d1u
#define PIN_SHOW_PPM   0xd0b25d7eu
#define PIN_TBL_COUNT 5391u
#define PIN_TOWN_INDEX 0xa700482du
#define PIN_TOWN_RGB   0xdb0743e9u
#define PIN_TOWN_PX    1342110l
#define MISS_CODE      0x100u
#define FONT_REL       "data/local/font/latin"
#define HDC_BASE       0x00020000u
#define ARENA          0x00100000u
#define A_STR          0x00010000u
#define A_RECT         0x00010100u
#define SCRATCH_CAP    8192u

static uint8_t *slurp(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (uint8_t *)malloc(sz ? (size_t)sz : 1);
    if (buf == NULL || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = (size_t)sz;
    return buf;
}

typedef struct {
    d2r_font_tbl font;
    d2r_dc6 sheet;
    uint8_t *tbuf, *dbuf;
} real_font;

/* One placement: render codes at a pen on a fresh town copy, compare
 * the WHOLE surface against the hand recomposition, and verify every
 * glyph rect in the written PPM read-back == frame-or-baseline and
 * every pixel outside the glyph rects == the untouched town. */
static void place_string(const real_font *rf, const uint16_t *codes,
                         size_t n, int32_t pen_x, int32_t pen_y,
                         const uint8_t *baseline, uint8_t *got, uint8_t *exp,
                         uint8_t *scratch, const char *outdir,
                         const char *ppm_name, long want_cells,
                         uint32_t want_fnv, uint32_t *out_fnv,
                         long *out_w, long *out_h) {
    d2r_surface s;
    s.w = TW; s.h = TH; s.pitch = TW; s.indices = got;
    memcpy(got, baseline, (size_t)TW * TH);
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
    d2r_font_raster_metrics mm;
    int rc = d2r_font_raster_text(&s, (size_t)TW * TH, &rf->font, &rf->sheet,
                                  codes, n, pen_x, pen_y, &ro, &mm);
    CHECK(rc == D2R_FONT_RASTER_OK);
    CHECK(mm.cells == want_cells);
    CHECK(mm.misses == 0);
    long cells = 0, misses = 0, height = 0;
    long width = paint_text(exp, baseline, TW, TH, &rf->font, &rf->sheet,
                            codes, n, pen_x, pen_y,
                            D2R_FONT_RASTER_MISS_SKIP, scratch, SCRATCH_CAP,
                            &cells, &misses, &height);
    CHECK(width == mm.width && height == mm.height && cells == mm.cells);
    CHECK(memcmp(got, exp, (size_t)TW * TH) == 0);
    uint32_t fnv = fnv1a(got, (size_t)TW * TH);

    /* PPM round-trip + per-glyph pixel read-back                     */
    char path[512];
    CHECK(snprintf(path, sizeof path, "%s/%s", outdir, ppm_name) <
          (int)sizeof path);
    uint8_t *rgb3 = index_to_rgb3(got, (size_t)TW * TH);
    CHECK(rgb3 != NULL);
    uint32_t ppm_fnv = 0;
    CHECK(write_ppm(path, rgb3, TW, TH, &ppm_fnv) == 0);
    CHECK(ppm_fnv == ppm_file_fnv(TW, TH, rgb3));
    free(rgb3);
    uint32_t rw = 0, rh = 0;
    uint8_t *back = read_ppm_channel(path, &rw, &rh, 0);
    CHECK(back != NULL && rw == TW && rh == TH);
    CHECK(memcmp(back, got, (size_t)TW * TH) == 0);

    /* walk the glyphs again in PAINTER ORDER: real font cells are
     * wider than the advance, so a later glyph's opaque pixels
     * overwrite earlier ink. Build the topmost-writer map and verify
     * the READ-BACK pixels: inside the union of glyph rects ==
     * topmost opaque frame pixel, else baseline; outside all rects ==
     * the untouched town (mismatch-counted: the loops visit ~1.5M
     * pixels each and the global CHECK counter must stay small)      */
    long pen = pen_x;
    size_t bad = 0, outside = 0;
    uint8_t *ink = (uint8_t *)calloc(TW, TH);      /* rect union mask  */
    int32_t *writer = (int32_t *)malloc((size_t)TW * TH * sizeof *writer);
    uint8_t *wpx = (uint8_t *)calloc(TW, TH);
    CHECK(ink != NULL && writer != NULL && wpx != NULL);
    for (size_t i = 0; i < (size_t)TW * TH; i++) writer[i] = -1;
    for (size_t k = 0; k < n; k++) {
        d2r_font_glyph g;
        CHECK(d2r_font_tbl_lookup(&rf->font, codes[k], &g) ==
              D2R_FONT_TBL_OK);
        const uint32_t fw = rf->sheet.frames[g.frame].width;
        const uint32_t fh = rf->sheet.frames[g.frame].height;
        CHECK(d2r_dc6_decode_frame(&rf->sheet, g.frame, scratch,
                                   SCRATCH_CAP) == (long)(fw * fh));
        for (uint32_t yy = 0; yy < fh; yy++) {
            for (uint32_t xx = 0; xx < fw; xx++) {
                int64_t X = (int64_t)pen + (int64_t)xx;
                int64_t Y = (int64_t)pen_y + (int64_t)yy;
                if (X < 0 || Y < 0 || X >= (int64_t)TW || Y >= (int64_t)TH)
                    continue;
                uint8_t frame_px = scratch[yy * fw + xx];
                size_t o = (size_t)Y * TW + (size_t)X;
                ink[o] = 1;
                if (frame_px != 0) {
                    writer[o] = (int32_t)k;
                    wpx[o] = frame_px;
                }
            }
        }
        pen += g.width;
    }
    for (size_t i = 0; i < (size_t)TW * TH; i++) {
        if (ink[i])
            bad += (back[i] != (writer[i] >= 0 ? wpx[i] : baseline[i]));
        else
            outside += (back[i] != baseline[i]);
    }
    CHECK(bad == 0);
    CHECK(outside == 0);
    if (fnv != want_fnv)
        fprintf(stderr, "placement fnv %08x != pin %08x\n", fnv,
                want_fnv);
    CHECK(fnv == want_fnv);              /* this lane's placement pin   */
    free(wpx);
    free(writer);
    free(ink);
    free(back);
    if (out_fnv) *out_fnv = fnv;
    if (out_w) *out_w = mm.width;
    if (out_h) *out_h = mm.height;
}

static int smoke_real(int argc, char **argv) {
    if (argc < 10) {
        fprintf(stderr, "usage: %s REAL <outdir> <DS1> <pal.dat|-> "
                        "<PL2|-> <string.tbl> <fontdir> <DT1>...\n",
                argv[0]);
        return 2;
    }
    const char *outdir = argv[2];
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "smoke: mkdir %s: %s\n", outdir, strerror(errno));
        return 2;
    }
    const char *ds1_path = argv[3];
    const char *pal_path = argv[4];
    const char *pl2_path = argv[5];
    const char *tbl_path = argv[6];
    const char *fontdir = argv[7];
    uint32_t nsets = (uint32_t)(argc - 8);
    if (nsets > 16) nsets = 16;

    /* ---- real town compose (town_palette / map_compose numbers) --- */
    uint8_t *ds1_bytes = NULL;
    size_t ds1_len = 0;
    d2r_ds1 map;
    int rc = d2r_ds1_from_file(&map, ds1_path, &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", ds1_path,
               d2r_ds1_errstr(rc));
        printf("text_over_map smoke: SKIP (no real evidence this run)\n");
        return 0;
    }
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    d2r_dt1 parsed[16];
    const d2r_dt1 *sets[16];
    uint8_t *set_bytes[16];
    size_t set_lens[16];
    uint32_t total_tiles = 0;
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        rc = d2r_dt1_from_file(&parsed[s], argv[8 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            printf("smoke: %s: %s — staging absent, SKIP\n", argv[8 + s],
                   d2r_dt1_errstr(rc));
            printf("text_over_map smoke: SKIP (no real evidence this "
                   "run)\n");
            free(ds1_bytes);
            return 0;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md    */

    uint8_t *baseline = (uint8_t *)calloc((size_t)TW, TH);
    d2r_surface town;
    town.w = TW; town.h = TH; town.pitch = TW; town.indices = baseline;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = TOWN_VIEW_X;
    o.view_y = TOWN_VIEW_Y;
    d2r_map_compose_stats st;
    long n = d2r_map_compose_multi(&map, sets, nsets, &town,
                                   (size_t)TW * TH, &o, &st);
    CHECK(n == PIN_TOWN_PX);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    uint32_t town_fnv = fnv1a(baseline, (size_t)TW * TH);
    CHECK(town_fnv == PIN_TOWN_INDEX); /* == map-compose sibling pin   */
    /* determinism: recompose from scratch, byte-identical            */
    {
        uint8_t *again = (uint8_t *)calloc((size_t)TW, TH);
        d2r_surface t2;
        t2.w = TW; t2.h = TH; t2.pitch = TW; t2.indices = again;
        CHECK(d2r_map_compose_multi(&map, sets, nsets, &t2,
                                    (size_t)TW * TH, &o, &st) ==
              PIN_TOWN_PX);
        CHECK(memcmp(again, baseline, (size_t)TW * TH) == 0);
        free(again);
    }

    /* ---- real string TBL: the font-real-render selection ---------- */
    size_t buf_len = 0;
    uint8_t *tbl_bytes = slurp(tbl_path, &buf_len);
    if (tbl_bytes == NULL) {
        printf("smoke: %s: read failed — SKIP\n", tbl_path);
        printf("text_over_map smoke: SKIP (no real evidence this run)\n");
        free(ds1_bytes);
        return 0;
    }
    d2r_tbl tbl;
    CHECK(d2r_tbl_open(&tbl, tbl_bytes, buf_len) == D2R_TBL_OK);
    CHECK(d2r_tbl_count(&tbl) == PIN_TBL_COUNT);
    char vals[4][64];
    uint32_t vlens[4];
    int have[4] = { 0, 0, 0, 0 };
    for (uint32_t i = 0; i < d2r_tbl_count(&tbl); i++) {
        uint32_t record = 0, vlen = 0;
        const char *key = NULL, *value = NULL;
        if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) !=
            D2R_TBL_OK)
            continue;
        if (vlen < 1u || vlen > 4u || vlen > 63u) continue;
        if (have[vlen - 1u]) continue;
        uint32_t j;
        for (j = 0; j < vlen; j++)
            if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E)
                break;
        if (j < vlen) continue;
        memcpy(vals[vlen - 1u], value, vlen);
        vals[vlen - 1u][vlen] = 0;
        vlens[vlen - 1u] = vlen;
        have[vlen - 1u] = 1;
    }
    /* records match the sibling lane's deterministic selection       */
    {
        uint32_t want_len[4] = { 1, 2, 3, 4 };
        for (uint32_t L = 0; L < 4u; L++) {
            uint32_t found = 0;
            for (uint32_t i = 0; i < d2r_tbl_count(&tbl) && !found; i++) {
                uint32_t record = 0, vlen = 0;
                const char *key = NULL, *value = NULL;
                if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) !=
                    D2R_TBL_OK)
                    continue;
                if (vlen != want_len[L]) continue;
                uint32_t j;
                for (j = 0; j < vlen; j++)
                    if ((uint8_t)value[j] < 0x20 ||
                        (uint8_t)value[j] > 0x7E)
                        break;
                if (j < vlen) continue;
                found = record;
            }
            CHECK(found == k_sel_record[L]);
            CHECK(have[L]);
            printf("real sel L=%u record=%u vlen=%u (pin OK)\n", L + 1u,
                   found, vlens[L]);
        }
    }

    /* ---- the four real font pairs x four real strings ------------- */
    uint8_t *scratch = (uint8_t *)malloc(SCRATCH_CAP);
    uint8_t *got = (uint8_t *)malloc((size_t)TW * TH);
    uint8_t *exp = (uint8_t *)malloc((size_t)TW * TH);
    uint8_t *dtc = (uint8_t *)malloc((size_t)TW * TH);
    uint32_t asis_fnv[4][4];
    d2r_memory *mem = d2r_mem_create(ARENA);
    CHECK(mem != NULL);

    /* deterministic pens: one per string, over town pixels           */
    static const int32_t pens[4][2] = {
        { 96, 128 }, { 704, 464 }, { 1184, 768 }, { 160, 832 }
    };

    for (uint32_t fi = 0; fi < 4u; fi++) {
        real_font rf;
        char path[512];
        size_t tlen = 0, dlen = 0;
        CHECK(snprintf(path, sizeof path, "%s/%s/%s.tbl", fontdir,
                       FONT_REL, k_font_names[fi]) < (int)sizeof path);
        rf.tbuf = slurp(path, &tlen);
        CHECK(snprintf(path, sizeof path, "%s/%s/%s.DC6", fontdir,
                       FONT_REL, k_font_names[fi]) < (int)sizeof path);
        rf.dbuf = slurp(path, &dlen);
        CHECK(rf.tbuf != NULL && rf.dbuf != NULL);
        CHECK(d2r_font_tbl_open(&rf.font, rf.tbuf, tlen) ==
              D2R_FONT_TBL_OK);
        CHECK(d2r_dc6_parse(&rf.sheet, rf.dbuf, dlen) == D2R_DC6_OK);

        /* structural pair scan (font-real-render invariants)         */
        CHECK(rf.font.glyph_count == 256);
        CHECK(rf.font.height == k_font_height[fi]);
        CHECK(rf.sheet.frame_count == 256);
        for (uint32_t i = 0; i < 256u; i++) {
            d2r_font_glyph g, gl;
            CHECK(d2r_font_tbl_at(&rf.font, i, &g) == D2R_FONT_TBL_OK);
            CHECK(g.code == i && g.frame == i && g.present == 1);
            CHECK(g.height == rf.font.height);
            CHECK(g.frame < rf.sheet.frame_count);
            CHECK(d2r_font_tbl_lookup(&rf.font, (uint16_t)i, &gl) ==
                  D2R_FONT_TBL_OK);
            CHECK(gl.code == g.code && gl.width == g.width &&
                  gl.height == g.height && gl.frame == g.frame);
        }
        for (uint32_t i = 0; i < 256u; i++)
            CHECK(rf.sheet.frames[i].width == k_font_cell[fi][0] &&
                  rf.sheet.frames[i].height == k_font_cell[fi][1]);

        /* frame-decode pin (cross-lane: FONT_REAL_PAIR.md)           */
        uint64_t fh = 0xcbf29ce484222325ull;
        uint32_t cell = k_font_cell[fi][0] * k_font_cell[fi][1];
        uint8_t *canvas = (uint8_t *)malloc(cell);
        for (uint32_t i = 0; i < 256u; i++) {
            CHECK(d2r_dc6_decode_frame(&rf.sheet, i, canvas, cell) ==
                  (long)cell);
            fh = fnv1a64(canvas, cell, fh);
        }
        free(canvas);
        {
            char pin[17];
            CHECK(snprintf(pin, sizeof pin, "%016llx",
                           (unsigned long long)fh) == 16);
            CHECK(strcmp(pin, k_frame_pins[fi]) == 0);
        }
        printf("real font %s hdrH=%u cell=%ux%u frames_fnv=%016llx "
               "(pin OK)\n", k_font_names[fi], rf.font.height,
               k_font_cell[fi][0], k_font_cell[fi][1],
               (unsigned long long)fh);

        /* four real strings over four town spots                     */
        for (uint32_t L = 0; L < 4u; L++) {
            uint16_t codes[4];
            long pw = 0, ph = 0;
            for (uint32_t j = 0; j < vlens[L]; j++)
                codes[j] = (uint16_t)(uint8_t)vals[L][j];
            char ppm[64];
            CHECK(snprintf(ppm, sizeof ppm, "%s_L%u_asis.ppm",
                           k_font_names[fi], L + 1u) < (int)sizeof ppm);
            place_string(&rf, codes, vlens[L], pens[L][0], pens[L][1],
                         baseline, got, exp, scratch, outdir, ppm,
                         (long)vlens[L], k_place_pins[fi][L],
                         &asis_fnv[fi][L], &pw, &ph);
            printf("real place font=%s L=%u pen=(%d,%d) w=%ld h=%ld "
                   "fnv=%08x ppm=%s\n", k_font_names[fi], L + 1u,
                   pens[L][0], pens[L][1], pw, ph, asis_fnv[fi][L], ppm);

            /* guest DrawTextA body: rect pen->corner, DT_TOP|LEFT    */
            memcpy(dtc, baseline, (size_t)TW * TH);
            d2r_surface s2;
            s2.w = TW; s2.h = TH; s2.pitch = TW; s2.indices = dtc;
            d2r_user32_text_ctx ctx;
            d2r_user32_text_ctx_init(&ctx, &rf.font, &rf.sheet, &s2,
                                     (size_t)TW * TH, scratch,
                                     SCRATCH_CAP);
            CHECK(d2r_user32_text_attach(HDC_BASE + 4u * fi, &ctx) ==
                  D2R_USER32_TEXT_OK);
            uint32_t a = A_STR;
            for (uint32_t j = 0; j < vlens[L]; j++)
                d2r_store8(mem, a++, (uint8_t)vals[L][j], 0);
            d2r_store8(mem, a, 0, 0);
            d2r_store32(mem, A_RECT, (uint32_t)pens[L][0], 0);
            d2r_store32(mem, A_RECT + 4u, (uint32_t)pens[L][1], 0);
            d2r_store32(mem, A_RECT + 8u, TW, 0);
            d2r_store32(mem, A_RECT + 12u, TH, 0);
            int drc = d2r_user32_text_draw_text_a(
                mem, HDC_BASE + 4u * fi, A_STR, -1, A_RECT,
                D2R_DT_TOP | D2R_DT_LEFT);
            CHECK(drc == (int)rf.font.height);
            uint32_t dfnv = fnv1a(dtc, (size_t)TW * TH);
            CHECK(dfnv == asis_fnv[fi][L]);
            d2r_user32_text_detach(HDC_BASE + 4u * fi);
            printf("real drawtext font=%s L=%u rc=%d fnv=%08x "
                   "(== font_raster)\n", k_font_names[fi], L + 1u, drc,
                   dfnv);

            /* miss rows over map pixels (font16 only: the budgeted
             * representative)                                        */
            if (fi == 0) {
                uint16_t missy[4];
                uint32_t k = vlens[L] / 2u;
                for (uint32_t j = 0; j < vlens[L]; j++)
                    missy[j] = (j == k) ? (uint16_t)MISS_CODE : codes[j];
                for (uint32_t v = 0; v < 2u; v++) {
                    uint8_t policy = v ? D2R_FONT_RASTER_MISS_STOP
                                       : D2R_FONT_RASTER_MISS_SKIP;
                    memcpy(got, baseline, (size_t)TW * TH);
                    d2r_surface s3;
                    s3.w = TW; s3.h = TH; s3.pitch = TW;
                    s3.indices = got;
                    d2r_font_raster_opts ro;
                    d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
                    ro.miss_policy = policy;
                    d2r_font_raster_metrics mm;
                    CHECK(d2r_font_raster_text(&s3, (size_t)TW * TH,
                                               &rf.font, &rf.sheet, missy,
                                               vlens[L], pens[L][0],
                                               pens[L][1], &ro, &mm) ==
                          D2R_FONT_RASTER_OK);
                    CHECK(mm.misses == 1);
                    /* truth: skip = miss deleted; stop = prefix      */
                    uint16_t truth[4];
                    size_t nt = 0;
                    if (v == 0) {
                        for (uint32_t j = 0; j < vlens[L]; j++)
                            if (j != k) truth[nt++] = codes[j];
                    } else {
                        for (uint32_t j = 0; j < k; j++)
                            truth[nt++] = codes[j];
                    }
                    long cells = 0, misses = 0, height = 0;
                    paint_text(exp, baseline, TW, TH, &rf.font,
                               &rf.sheet, truth, nt, pens[L][0],
                               pens[L][1], D2R_FONT_RASTER_MISS_SKIP,
                               scratch, SCRATCH_CAP, &cells, &misses,
                               &height);
                    CHECK(memcmp(got, exp, (size_t)TW * TH) == 0);
                    CHECK(mm.cells == (long)nt);
                    uint32_t mfnv = fnv1a(got, (size_t)TW * TH);
                    CHECK(mfnv == k_miss_pins[L][v]);
                    printf("real miss font=%s L=%u variant=%s cells=%ld "
                           "fnv=%08x (== deleted/prefix compose, pin "
                           "OK)\n",
                           k_font_names[fi], L + 1u, v ? "stop" : "skip",
                           (long)nt, mfnv);
                }
            }
        }

        /* edge-clip placement: font42 L4 hangs off the right edge    */
        if (fi == 3) {
            uint16_t codes[4];
            uint32_t cfnv = 0;
            for (uint32_t j = 0; j < vlens[3]; j++)
                codes[j] = (uint16_t)(uint8_t)vals[3][j];
            place_string(&rf, codes, vlens[3], (int32_t)TW - 56, 640,
                         baseline, got, exp, scratch, outdir,
                         "font42_L4_clip.ppm", (long)vlens[3], PIN_CLIP,
                         &cfnv, NULL, NULL);
            printf("real clip font=font42 L=4 pen=(%d,640) fnv=%08x "
                   "clipped at right edge: full-surface memcmp OK\n",
                   TW - 56, cfnv);
        }
        d2r_dc6_free(&rf.sheet);
        free(rf.tbuf);
        free(rf.dbuf);
    }
    d2r_user32_text_reset();

    /* ---- showcase: all four font16 strings on ONE town frame, -----
     * ---- real ACT1 palette applied, viewable RGB PPM ------------- */
    {
        real_font rf;
        char path[512];
        size_t tlen = 0, dlen = 0;
        CHECK(snprintf(path, sizeof path, "%s/%s/font16.tbl", fontdir,
                       FONT_REL) < (int)sizeof path);
        rf.tbuf = slurp(path, &tlen);
        CHECK(snprintf(path, sizeof path, "%s/%s/font16.DC6", fontdir,
                       FONT_REL) < (int)sizeof path);
        rf.dbuf = slurp(path, &dlen);
        CHECK(rf.tbuf != NULL && rf.dbuf != NULL);
        CHECK(d2r_font_tbl_open(&rf.font, rf.tbuf, tlen) ==
              D2R_FONT_TBL_OK);
        CHECK(d2r_dc6_parse(&rf.sheet, rf.dbuf, dlen) == D2R_DC6_OK);
        memcpy(got, baseline, (size_t)TW * TH);
        d2r_surface s4;
        s4.w = TW; s4.h = TH; s4.pitch = TW; s4.indices = got;
        for (uint32_t L = 0; L < 4u; L++) {
            uint16_t codes[4];
            for (uint32_t j = 0; j < vlens[L]; j++)
                codes[j] = (uint16_t)(uint8_t)vals[L][j];
            d2r_font_raster_opts ro;
            d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
            CHECK(d2r_font_raster_text(&s4, (size_t)TW * TH, &rf.font,
                                       &rf.sheet, codes, vlens[L],
                                       pens[L][0], pens[L][1], &ro,
                                       NULL) == D2R_FONT_RASTER_OK);
        }
        uint32_t show_fnv = fnv1a(got, (size_t)TW * TH);
        CHECK(show_fnv == PIN_SHOW_INDEX);
        CHECK(show_fnv != town_fnv);

        size_t npix = (size_t)TW * TH;
        uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
        uint32_t *rgb2 = (uint32_t *)malloc(npix * sizeof *rgb2);
        CHECK(rgb != NULL && rgb2 != NULL);

        /* baseline palette pin (town_palette smoke: db0743e9)        */
        d2r_palette pal;
        int have_pal = 0;
        if (strcmp(pal_path, "-") != 0) {
            CHECK(d2r_pal_from_dat_file(&pal, pal_path) == D2R_PAL_OK);
            d2r_palette_apply(&pal, baseline, rgb2, npix);
            CHECK(fnv1a((uint8_t *)rgb2, npix * sizeof *rgb2) ==
                  PIN_TOWN_RGB);
            have_pal = 1;
        }
        if (strcmp(pl2_path, "-") != 0) {
            d2r_pl2 pl2;
            uint8_t *pl2_bytes = NULL;
            size_t pl2_len = 0;
            CHECK(d2r_pl2_from_file(&pl2, pl2_path, &pl2_bytes,
                                    &pl2_len) == D2R_PAL_OK);
            CHECK(pl2_len == D2R_PL2_SIZE);
            d2r_palette base2;
            CHECK(d2r_pl2_base_palette(&pl2, &base2) == D2R_PAL_OK);
            d2r_palette_apply(&base2, baseline, rgb, npix);
            CHECK(fnv1a((uint8_t *)rgb, npix * sizeof *rgb) ==
                  PIN_TOWN_RGB); /* == pal.dat: entry-for-entry equal  */
            free(pl2_bytes);
        }
        CHECK(have_pal);
        d2r_palette_apply(&pal, got, rgb, npix);
        uint32_t rgb_fnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
        CHECK(rgb_fnv == PIN_SHOW_RGB);
        CHECK(snprintf(path, sizeof path, "%s/town_text_act1.ppm",
                       outdir) < (int)sizeof path);
        uint8_t *rgb3 = rgb32_to_rgb3(rgb, npix);
        CHECK(rgb3 != NULL);
        uint32_t ppm_fnv = 0;
        CHECK(write_ppm(path, rgb3, TW, TH, &ppm_fnv) == 0);
        CHECK(ppm_fnv == PIN_SHOW_PPM);
        CHECK(ppm_fnv == ppm_file_fnv(TW, TH, rgb3));
        free(rgb3);
        /* read the RGB PPM back: every pixel == pal.c[town index]
         * (mismatch-counted: ~4.7M comparisons)                      */
        uint32_t rw = 0, rh = 0;
        uint8_t *rch = read_ppm_channel(path, &rw, &rh, 0);
        uint8_t *gch = read_ppm_channel(path, &rw, &rh, 1);
        uint8_t *bch = read_ppm_channel(path, &rw, &rh, 2);
        CHECK(rch && gch && bch && rw == TW && rh == TH);
        size_t bad = 0;
        for (size_t i = 0; i < npix; i++) {
            if (rch[i] != d2r_rgba_r(pal.c[got[i]]) ||
                gch[i] != d2r_rgba_g(pal.c[got[i]]) ||
                bch[i] != d2r_rgba_b(pal.c[got[i]]))
                bad++;
        }
        CHECK(bad == 0);
        free(rch);
        free(gch);
        free(bch);
        printf("real showcase index_fnv=%08x rgb_fnv=%08x "
               "ppm_fnv=%08x (4 strings x font16 on one town frame, "
               "ACT1 palette, read-back pure-LUT)\n",
               show_fnv, rgb_fnv, ppm_fnv);
        free(rgb);
        free(rgb2);
        d2r_dc6_free(&rf.sheet);
        free(rf.tbuf);
        free(rf.dbuf);
    }

    d2r_mem_destroy(mem);
    free(dtc);
    free(exp);
    free(got);
    free(scratch);
    free(tbl_bytes);
    free(baseline);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("text_over_map smoke: OK (%d checks)\n", g_checks);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_authored(argc >= 2 ? argv[1] : NULL);
    printf("text_over_map: PASS (%d checks)\n", g_checks);
    return 0;
}
