/* multiline_drawtext_test.c — DT_WORDBREAK-style MULTI-LINE DrawTextA
 * layout over REAL UI panels on the REAL composed town render
 * (wave 44 bench lane glm2-multiline-drawtext; text-over-map proposal 3).
 *
 * Wave-44 lane-test convention (docs/fleet/outbox/glm2-text-over-map.md):
 * lives under tests/glm_wave2/, NOT under the `make runtime` wildcard.
 * Build & run with the full render+text link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/multiline_drawtext_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
 *     runtime/src/tbl.c runtime/src/font_tbl.c runtime/src/dc6.c \
 *     runtime/src/font_raster.c runtime/src/address_space.c \
 *     runtime/src/user32_text_adapters.c runtime/src/user32shim.c \
 *     runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *     runtime/src/pe_image.c
 *   ./out [authored-ppm-outdir]
 *
 * Real-smoke variant (explicit; SKIPs when the READ-ONLY reflink staging
 * is absent; PPMs under build/ only — never any Blizzard bytes in git):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat|-> <ACT1/Pal.PL2|-> \
 *        <ENG/string.tbl> <font-staging-root> <floor.dt1> <fence.dt1> \
 *        <objects.dt1> <trees.dt1> <menupanel.DC6> <ctrlpnl7.DC6>
 *
 *   <font-staging-root> holds data/local/font/latin/font16.{tbl,DC6}.
 *
 * WHICH IMPLEMENTATION (mission question, answered): the production
 * DrawTextA body d2r_user32_text_draw_text_a does NOT wrap — its header
 * states "Unsupported, treated as absent: WORDBREAK (no wrap)" and the
 * body only splits on '\n' (next_line). THIS LANE therefore implements
 * the word-wrap rectangle layout IN THE HARNESS (md_wrap below) and
 * consumes font_raster measure/text and the DrawTextA body READ-ONLY.
 * Production wiring of this contract into user32_text_adapters.c is a
 * PROPOSAL (outbox), not an edit — and is pinned here as a regression
 * row: the body with DT_WORDBREAK set renders the UNWRAPPED string.
 *
 * HARNESS WRAP CONTRACT (stated, then asserted — no wishful semantics):
 *  - Words are maximal runs of non-space codes; ' ' (0x20) separates.
 *    Explicit '\n' is a hard break honored BEFORE wrapping (a doubled
 *    break yields one empty line).
 *  - Greedy fill left-to-right from rc.x: a word with `s` separator
 *    spaces before it stays on the current line iff
 *    pen_rel + s*space_advance + word_width <= rc.w. Widths are
 *    d2r_font_raster_measure advance sums — exactly the metric
 *    font_raster renders with, so layout math and pixels share one
 *    truth (the real font16 space frame is verified fully transparent,
 *    so per-word draws and whole-line slices paint identical pixels).
 *  - At a break ALL separator spaces around it are consumed and never
 *    rendered (no trailing spaces at line ends, no leading spaces on
 *    continuation lines); the rendered line slice runs first-word-start
 *    .. last-word-end (interior spaces INCLUDED — each advances).
 *  - Lines lay downward from rc.y with the KNOWN ADVANCE = the font
 *    header height (the production line_advance default). Word pens are
 *    recorded per word — the wrap-break table (word, line, pen).
 *  - OVERLONG WORD (honest behavior label): a word wider than the whole
 *    rc is NOT hard-broken (character-level breaking is version-
 *    dependent in Win32 and out of scope) — it is placed ALONE on its
 *    own line, the line is labeled "overflow", and the wrap continues
 *    after it. rc width is a WRAPPING constraint here, not a clip box;
 *    only the surface/raster edge clips pixels.
 *  - EMPTY line (hard-break pair) renders nothing and consumes one
 *    advance; EMPTY TEXT lays out 0 lines.
 *
 * VERIFICATION per real block (A over menupanel, B over ctrlpnl7, both
 * on the real 1616x968 town):
 *  - one-pass render (per-WORD draws at the recorded pens) memcmp'd
 *    WHOLE-surface against the SEQUENTIAL line-by-line compose (per-LINE
 *    whole-slice draws at rect.x / per-line pen_y) — equality proves the
 *    recorded word pens are exactly the whole-line advance positions
 *    (spaces advance, kerning-free, painter order line-by-line).
 *  - per-line PROBE pixels (>= 8 per non-empty line, first opaque
 *    pixels of the line's glyph stream) verified in the WRITTEN PPM
 *    read-back against the topmost-writer index; the WHOLE surface is
 *    then verified exhaustively (inside the glyph-rect union == the
 *    topmost opaque writer in global painter order — real font cells
 *    are wider than the advance and overlap — else the baseline;
 *    outside the union == the untouched town+panel).
 *  - rc/FNV cross-checks vs font_raster AND the production DrawTextA
 *    body: per-line guest DrawTextA (DT_TOP|DT_LEFT, rect = line pen ->
 *    surface corner) returns the font header height and composes to the
 *    SAME whole-surface FNV as the wrap render; the full string through
 *    the production DT_CALCRECT reports the UNWRAPPED width (strictly
 *    greater than rc.w — the fact that forces the wrap) and a 1-line
 *    height, while the wrap layout height is nlines * advance; the
 *    production body with DT_WORDBREAK is pinned to leave the surface
 *    IDENTICAL to the unwrapped render (it ignores the flag).
 *
 * Authored tier (always runs, no staging): 1x1 DS1/DT1 town through the
 * real map_compose + a raster_fill panel stand-in + a 5-glyph authored
 * font (blank space glyph, hole-y 'A', 9-px too-long 'D'); edge cases:
 * clean 3-line wrap, separator/trailing-space consumption, interior
 * multi-space advance, empty line/text, overlong word (overflow label),
 * the production WORDBREAK-absence pin and the CALCRECT contrast.
 *
 * Cross-lane pins (regression guards over deterministic bytes): town
 * index FNV a700482d == MAP_COMPOSE/town_palette; combined town+panels
 * FNV fdef2ecd == UI_PANEL_COMPOSE; menupanel/ctrlpnl7 decode FNVs,
 * sizes and transparency counts == UI_PANEL_COMPOSE; font16 frame-decode
 * FNV-1a-64 6bf39c0a0a9010ff == FONT_REAL_PAIR run-001; ENG string.tbl
 * record count 5391 == TBL_REAL_VERIFY/text-over-map; the combined
 * town+panels index fdef2ecd and RGB d983d735 == UI_PANEL_COMPOSE
 * (this lane's baseline carries the panels; the panels-free town pins
 * a700482d/db0743e9 stay in map-compose/town-palette).
 *
 * Honesty: strings, fonts, map, panels and palette are the game's own
 * bytes (reflink-copied under build/, never committed); the RENDERER and
 * the wrap layout are ours. Pixel truth here is intra-pipeline (render
 * == hand/sequential recomposition + PPM read-backs + cross-lane pins);
 * pixel truth vs the ORIGINAL renderer is the render-lane comparison —
 * not claimed. Per-pixel loops are mismatch counters (one CHECK per
 * loop). Wrap tables (word, line, pen) are written under build/ per
 * block; docs carry record numbers and hashes only.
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

/* Discovery build (-DPIN_DISCOVER=1) prints this lane's pin values
 * instead of enforcing them; the shipped default (0) is strict. */
#ifndef PIN_DISCOVER
#define PIN_DISCOVER 0
#endif

#define PIN_U32(pin_name, got, want)                                    \
    do {                                                                \
        if (PIN_DISCOVER) {                                             \
            printf("pin %s = 0x%08x\n", pin_name,                       \
                   (unsigned)(uint32_t)(got));                          \
        } else {                                                        \
            CHECK((uint32_t)(got) == (uint32_t)(want));                 \
        }                                                               \
    } while (0)

#define PIN_U32_DEC(pin_name, got, want)                                \
    do {                                                                \
        if (PIN_DISCOVER) {                                             \
            printf("pin %s = %u\n", pin_name, (unsigned)(got));         \
        } else {                                                        \
            CHECK((uint32_t)(got) == (uint32_t)(want));                 \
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

/* FNV-1a 64-bit chained over decoded frame pixels (FONT_REAL_PAIR pin
 * convention). */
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

/* ---- authored font fixture encoder (font_real_render layout) -----
 * Header: "Woo!" + u16 version(1) + u32 locale + u8 height + u8 width;
 * then 14-byte records. */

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

/* ------------------------------------------------------------------ *
 * THE WRAP LAYOUT (this lane's implementation — see the header
 * contract). Pure layout: d2r_font_raster_measure only, no pixels.
 * ------------------------------------------------------------------ */

#define MD_MAX_LINES 32u
#define MD_MAX_WORDS 128u
#define MD_SPACE     0x20u

typedef struct {
    size_t   start, len;  /* word slice within the code array          */
    long     width;       /* measured advance sum                      */
    int32_t  pen_x;       /* absolute pen for the word draw            */
} md_word;

typedef struct {
    uint32_t first, count;      /* word range [first, first+count)      */
    size_t   slice_start, slice_len; /* rendered slice: interior spaces
                                  * included, break spaces excluded     */
    int32_t  pen_y;
    long     width;
    const char *label;    /* "wrap" | "hard" | "end" | "empty" |
                             "overflow" (the honest overlong-word row)   */
} md_line;

typedef struct {
    md_word  word[MD_MAX_WORDS];
    uint32_t nwords;
    md_line  line[MD_MAX_LINES];
    uint32_t nlines;
    long     max_width;   /* max rendered-line advance                 */
    long     needs_h;     /* nlines * advance (the wrap rc height)     */
    uint32_t overflow;    /* words wider than the whole rect (HONEST)  */
    int      line_overflow; /* transient: current line holds an
                             * overlong word (label "overflow")         */
    int32_t  rect_x, rect_y;
    uint32_t rect_w;
    uint32_t advance;     /* line advance used (font header height)    */
} md_layout;

static long md_measure(const d2r_font_tbl *font, const d2r_dc6 *sheet,
                       const uint16_t *codes, size_t n,
                       const d2r_font_raster_opts *opts) {
    d2r_font_raster_metrics m;
    CHECK(d2r_font_raster_measure(font, sheet, codes, n, opts, &m) ==
          D2R_FONT_RASTER_OK);
    CHECK(m.misses == 0); /* the wrap layout requires a total font */
    return m.width;
}

/* Flush the words [line_first, nwords) as the next line of `lay`. */
static int md_flush(md_layout *lay, uint32_t line_first, size_t end_off,
                    const char *why) {
    if (lay->nlines >= MD_MAX_LINES) return -1;
    md_line *L = &lay->line[lay->nlines];
    L->first = line_first;
    L->count = lay->nwords - line_first;
    L->pen_y = lay->rect_y +
               (int32_t)((long)lay->advance * (long)lay->nlines);
    if (L->count) {
        const md_word *f = &lay->word[line_first];
        const md_word *l = &lay->word[lay->nwords - 1];
        L->slice_start = f->start;
        L->slice_len = l->start + l->len - f->start;
        L->width = (long)(l->pen_x - lay->rect_x) + l->width;
        L->label = lay->line_overflow ? "overflow" : why;
    } else {
        L->slice_start = end_off;
        L->slice_len = 0;
        L->width = 0;
        L->label = "empty";
    }
    if (L->width > lay->max_width) lay->max_width = L->width;
    lay->nlines++;
    lay->line_overflow = 0;
    return 0;
}

/* Wrap `n` codes into `lay` for rect (rect_x, rect_y, w=rect_w, ...).
 * Returns 0 on success, -1 when a table capacity is exceeded. */
static int md_wrap(const d2r_font_tbl *font, const d2r_dc6 *sheet,
                   const uint16_t *codes, size_t n,
                   int32_t rect_x, int32_t rect_y, uint32_t rect_w,
                   const d2r_font_raster_opts *opts, md_layout *lay) {
    memset(lay, 0, sizeof *lay);
    lay->rect_x = rect_x;
    lay->rect_y = rect_y;
    lay->rect_w = rect_w;
    lay->advance = font->height; /* the known advance */
    if (n == 0) return 0;        /* empty text: 0 lines */
    const uint16_t sp = MD_SPACE;
    long space_w = md_measure(font, sheet, &sp, 1, opts);
    uint32_t line_first = 0;
    int32_t pen = rect_x;
    size_t sep = 0;              /* separator spaces pending            */
    size_t i = 0;
    for (;;) {
        if (i == n || codes[i] == '\n') { /* hard break or end of text */
            if (md_flush(lay, line_first, i, i == n ? "end" : "hard") != 0)
                return -1;
            line_first = lay->nwords;
            pen = rect_x;
            sep = 0;
            if (i == n) break;
            i++; /* skip '\n' */
            continue;
        }
        size_t ws = i;
        while (i < n && codes[i] != MD_SPACE && codes[i] != '\n') i++;
        size_t wl = i - ws;
        CHECK(wl > 0);
        long ww = md_measure(font, sheet, codes + ws, wl, opts);
        int alone = ww > (long)rect_w;
        int have_words = lay->nwords > line_first;
        int fits = (long)(pen - rect_x) + (long)sep * space_w + ww <=
                   (long)rect_w;
        if (have_words && (!fits || alone)) { /* greedy break            */
            if (md_flush(lay, line_first, i, "wrap") != 0) return -1;
            line_first = lay->nwords;
            pen = rect_x;
            sep = 0; /* break consumes the separator spaces            */
        }
        if (lay->nwords >= MD_MAX_WORDS) return -1;
        md_word *W = &lay->word[lay->nwords++];
        W->start = ws;
        W->len = wl;
        W->width = ww;
        W->pen_x = pen + (int32_t)((long)sep * space_w);
        pen = W->pen_x + (int32_t)ww;
        sep = 0;
        if (alone) { /* HONEST overlong-word label                      */
            lay->overflow++;
            lay->line_overflow = 1;
        }
        while (i < n && codes[i] == MD_SPACE) {
            sep++;
            i++;
        }
    }
    lay->needs_h = (long)lay->nlines * (long)lay->advance;
    return 0;
}

/* One-pass renderer: baseline copy, then per-WORD draws at the
 * recorded pens (the natural wrap implementation). */
static void md_draw_one_pass(d2r_surface *s, size_t sbytes,
                             const uint8_t *baseline, size_t npix,
                             const md_layout *lay, const uint16_t *codes,
                             const d2r_font_tbl *font, const d2r_dc6 *sheet,
                             const d2r_font_raster_opts *opts) {
    memcpy(s->indices, baseline, npix);
    for (uint32_t l = 0; l < lay->nlines; l++) {
        const md_line *L = &lay->line[l];
        for (uint32_t k = 0; k < L->count; k++) {
            const md_word *W = &lay->word[L->first + k];
            CHECK(d2r_font_raster_text(s, sbytes, font, sheet,
                                       codes + W->start, W->len,
                                       W->pen_x, L->pen_y, opts,
                                       NULL) == D2R_FONT_RASTER_OK);
        }
    }
}

/* Sequential truth: per-LINE whole-slice draws at (rect.x, pen_y). */
static void md_draw_sequential(d2r_surface *s, size_t sbytes,
                               const uint8_t *baseline, size_t npix,
                               const md_layout *lay, const uint16_t *codes,
                               const d2r_font_tbl *font,
                               const d2r_dc6 *sheet,
                               const d2r_font_raster_opts *opts) {
    memcpy(s->indices, baseline, npix);
    for (uint32_t l = 0; l < lay->nlines; l++) {
        const md_line *L = &lay->line[l];
        if (!L->slice_len) continue; /* empty line: nothing, one advance */
        CHECK(d2r_font_raster_text(s, sbytes, font, sheet,
                                   codes + L->slice_start, L->slice_len,
                                   lay->rect_x, L->pen_y, opts,
                                   NULL) == D2R_FONT_RASTER_OK);
    }
}

/* Dump the wrap-break table (word, line, pen) — build/ evidence only. */
static void md_dump_table(const md_layout *lay, const uint16_t *codes,
                          const char *block, FILE *f) {
    fprintf(f, "block=%s rect=(%d,%d w=%u) advance=%u nlines=%u "
               "needs_h=%ld max_w=%ld overflow=%u\n", block, lay->rect_x,
            lay->rect_y, lay->rect_w, lay->advance, lay->nlines,
            lay->needs_h, lay->max_width, lay->overflow);
    for (uint32_t l = 0; l < lay->nlines; l++) {
        const md_line *L = &lay->line[l];
        fprintf(f, "block=%s line=%u label=%s pen_y=%d w=%ld words=%u\n",
                block, l, L->label, L->pen_y, L->width, L->count);
        for (uint32_t k = 0; k < L->count; k++) {
            const md_word *W = &lay->word[L->first + k];
            fprintf(f, "block=%s line=%u word=%u pen=(%d,%d) w=%ld "
                       "slice=[%zu,%zu) text=\"", block, l, k, W->pen_x,
                    L->pen_y, W->width, W->start, W->len);
            for (size_t j = 0; j < W->len; j++)
                fputc((int)codes[W->start + j], f);
            fprintf(f, "\"\n");
        }
    }
}

/* ------------------------------------------------------------------ *
 * Topmost-writer pixel truth over a whole wrapped block (prior-art
 * painter-order map: real font cells overlap, later opaque pixels
 * win; transparent pixels of a later glyph leave earlier ink).
 * ------------------------------------------------------------------ */

typedef struct {
    uint8_t *ink;    /* rect-union mask                            */
    int32_t *writer; /* last global opaque writer glyph, -1 none   */
    uint8_t *wpx;    /* that writer's pixel                        */
    uint32_t w, h;
} md_writer_map;

static void md_writer_build(md_writer_map *m, uint32_t w, uint32_t h,
                            const md_layout *lay, const uint16_t *codes,
                            const d2r_font_tbl *font, const d2r_dc6 *sheet,
                            uint8_t *scratch, size_t scratch_len) {
    m->w = w;
    m->h = h;
    m->ink = (uint8_t *)calloc(w, h);
    m->writer = (int32_t *)malloc((size_t)w * h * sizeof *m->writer);
    m->wpx = (uint8_t *)calloc(w, h);
    CHECK(m->ink && m->writer && m->wpx);
    for (size_t i = 0; i < (size_t)w * h; i++) m->writer[i] = -1;
    int32_t g = 0;
    for (uint32_t l = 0; l < lay->nlines; l++) {
        const md_line *L = &lay->line[l];
        for (uint32_t k = 0; k < L->count; k++) {
            const md_word *W = &lay->word[L->first + k];
            int32_t pen = W->pen_x;
            for (size_t j = 0; j < W->len; j++) {
                d2r_font_glyph fg;
                CHECK(d2r_font_tbl_lookup(font, codes[W->start + j],
                                          &fg) == D2R_FONT_TBL_OK);
                const uint32_t fw = sheet->frames[fg.frame].width;
                const uint32_t fh = sheet->frames[fg.frame].height;
                CHECK(d2r_dc6_decode_frame(sheet, fg.frame, scratch,
                                           scratch_len) ==
                      (long)(fw * fh));
                for (uint32_t yy = 0; yy < fh; yy++) {
                    for (uint32_t xx = 0; xx < fw; xx++) {
                        int64_t X = (int64_t)pen + (int64_t)xx;
                        int64_t Y = (int64_t)L->pen_y + (int64_t)yy;
                        if (X < 0 || Y < 0 || X >= (int64_t)w ||
                            Y >= (int64_t)h)
                            continue; /* raster clip                 */
                        uint8_t px = scratch[yy * fw + xx];
                        size_t o = (size_t)Y * w + (size_t)X;
                        m->ink[o] = 1;
                        if (px != 0) {
                            m->writer[o] = g;
                            m->wpx[o] = px;
                        }
                    }
                }
                pen += fg.width;
            }
            g++;
        }
    }
}

static void md_writer_free(md_writer_map *m) {
    free(m->ink);
    free(m->writer);
    free(m->wpx);
    memset(m, 0, sizeof *m);
}

/* >= 8 probe pixels per non-empty line: the first opaque pixels of the
 * line's glyph stream, expected = the topmost-writer index at each. */
#define MD_PROBES_PER_LINE 8u
typedef struct { int32_t x, y; uint8_t want; } md_probe;

static uint32_t md_line_probes(const md_layout *lay, uint32_t l,
                               const md_writer_map *m,
                               const uint16_t *codes,
                               const d2r_font_tbl *font,
                               const d2r_dc6 *sheet, uint8_t *scratch,
                               size_t scratch_len, md_probe *out) {
    uint32_t np = 0;
    const md_line *L = &lay->line[l];
    for (uint32_t k = 0; k < L->count && np < MD_PROBES_PER_LINE; k++) {
        const md_word *W = &lay->word[L->first + k];
        int32_t pen = W->pen_x;
        for (size_t j = 0; j < W->len && np < MD_PROBES_PER_LINE; j++) {
            d2r_font_glyph fg;
            CHECK(d2r_font_tbl_lookup(font, codes[W->start + j], &fg) ==
                  D2R_FONT_TBL_OK);
            const uint32_t fw = sheet->frames[fg.frame].width;
            const uint32_t fh = sheet->frames[fg.frame].height;
            CHECK(d2r_dc6_decode_frame(sheet, fg.frame, scratch,
                                       scratch_len) == (long)(fw * fh));
            for (uint32_t yy = 0; yy < fh && np < MD_PROBES_PER_LINE;
                 yy++) {
                for (uint32_t xx = 0; xx < fw && np < MD_PROBES_PER_LINE;
                     xx++) {
                    if (scratch[yy * fw + xx] == 0) continue;
                    int64_t X = (int64_t)pen + (int64_t)xx;
                    int64_t Y = (int64_t)L->pen_y + (int64_t)yy;
                    if (X < 0 || Y < 0 || X >= (int64_t)m->w ||
                        Y >= (int64_t)m->h)
                        continue;
                    size_t o = (size_t)Y * m->w + (size_t)X;
                    CHECK(m->ink[o]); /* a first-opaque probe pixel is
                                       * inside the union by defini-
                                       * tion; belt and suspenders    */
                    out[np].x = (int32_t)X;
                    out[np].y = (int32_t)Y;
                    out[np].want = m->wpx[o];
                    np++;
                }
            }
            pen += fg.width;
        }
    }
    return np;
}

/* ------------------------------------------------------------------ *
 * 1. AUTHORED tier: edge cases + the production-body regression rows,
 * over a 1x1 authored town + raster_fill panel stand-in.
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

#define AW 64u
#define AH 48u

/* ' ' adv 1 blank 1x1; 'A' adv 3 (hole); 'B' adv 2; 'C' adv 4;
 * 'D' adv 9 — the too-long word for rect w 8. */
static const uint8_t frame_sp[1] = { 0x00 };
static const uint8_t frame_a[6] = { 0x91, 0x92, 0x93, 0x94, 0x00, 0x95 };
static const uint8_t frame_b[4] = { 0x81, 0x82, 0x83, 0x84 };
static const uint8_t frame_c[8] = { 0xA1, 0xA2, 0xA3, 0xA4,
                                    0xA5, 0xA6, 0xA7, 0xA8 };
static const uint8_t frame_d[18] = { 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6,
                                     0xB7, 0xB8, 0xB9, 0xBA, 0xBB, 0xBC,
                                     0xBD, 0xBE, 0xBF, 0xC1, 0xC2, 0xC3 };

#define A_RX 8
#define A_RY 16

static void test_authored(const char *outdir) {
    /* composed 1x1 town + panel stand-in                             */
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

    uint8_t *base = (uint8_t *)calloc(AW, AH);
    d2r_surface s;
    s.w = AW; s.h = AH; s.pitch = AW; s.indices = base;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    CHECK(d2r_map_compose(&map, &dt1, &s, (size_t)AW * AH, &o, NULL) == 9);
    /* the panel stand-in: a real raster fill (opaque 0x5A rect)      */
    d2r_raster_rect panel = { 4, 10, 56, 30 };
    CHECK(d2r_raster_fill(&s, (size_t)AW * AH, &panel, 0x5A) == 0);
    CHECK(base[10 * AW + 4] == 0x5A && base[39 * AW + 59] == 0x5A);
    CHECK(base[0 * AW + 2] == 0x11); /* town ink survives above       */
    uint32_t base_fnv = fnv1a(base, (size_t)AW * AH);

    /* authored font                                                  */
    const uint16_t codes5[5] = { MD_SPACE, 0x41, 0x42, 0x43, 0x44 };
    const uint8_t adv5[5] = { 1, 3, 2, 4, 9 };
    const uint8_t gh5[5] = { 1, 2, 2, 2, 2 };
    vec t = { NULL, 0, 0 };
    build_font_tbl(&t, 2, 3, codes5, adv5, gh5, 5);
    const uint8_t *frames_px[5] = { frame_sp, frame_a, frame_b, frame_c,
                                    frame_d };
    const uint32_t fw[5] = { 1, 3, 2, 4, 9 }, fh[5] = { 1, 2, 2, 2, 2 };
    vec d = { NULL, 0, 0 };
    build_dc6(&d, frames_px, fw, fh, 5);
    d2r_font_tbl font;
    d2r_dc6 sheet;
    CHECK(d2r_font_tbl_open(&font, t.buf, t.len) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&sheet, d.buf, d.len) == D2R_DC6_OK);
    CHECK(font.height == 2); /* the known advance for every layout    */

    uint8_t scratch[64];
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, sizeof scratch);

    /* A1: clean 3-line wrap "AB B C" at rect w 6                     */
    const char *txt_a1 = "AB B C";
    uint16_t ca1[16];
    size_t na1 = strlen(txt_a1);
    for (size_t i = 0; i < na1; i++) ca1[i] = (uint16_t)(uint8_t)txt_a1[i];
    md_layout lay;
    CHECK(md_wrap(&font, &sheet, ca1, na1, A_RX, A_RY, 6, &ro, &lay) == 0);
    CHECK(lay.nlines == 3 && lay.nwords == 3 && lay.overflow == 0);
    CHECK(lay.max_width == 5 && lay.advance == 2 && lay.needs_h == 6);
    CHECK(lay.line[0].label != NULL && !strcmp(lay.line[0].label, "wrap"));
    CHECK(lay.line[0].count == 1 && lay.line[0].width == 5 &&
          lay.line[0].pen_y == A_RY); /* "AB" — one word            */
    CHECK(lay.word[0].pen_x == A_RX && lay.word[0].width == 5); /* "AB" */
    CHECK(lay.line[1].count == 1 && lay.line[1].width == 2 &&
          lay.line[1].pen_y == A_RY + 2);
    CHECK(lay.word[1].pen_x == A_RX && lay.word[1].width == 2); /* "B" */
    CHECK(lay.line[2].count == 1 && lay.line[2].width == 4 &&
          lay.line[2].pen_y == A_RY + 4);
    CHECK(lay.word[2].pen_x == A_RX && lay.word[2].width == 4); /* "C" */
    /* slices: interior spaces included, break spaces excluded        */
    CHECK(lay.line[0].slice_len == 2); /* "AB"                        */
    CHECK(lay.line[1].slice_len == 1); /* "B"                         */
    CHECK(lay.line[2].slice_len == 1); /* "C"                         */

    uint8_t *got = (uint8_t *)malloc((size_t)AW * AH);
    uint8_t *seq = (uint8_t *)malloc((size_t)AW * AH);
    d2r_surface sg, ss;
    sg.w = AW; sg.h = AH; sg.pitch = AW; sg.indices = got;
    ss.w = AW; ss.h = AH; ss.pitch = AW; ss.indices = seq;
    md_draw_one_pass(&sg, (size_t)AW * AH, base, (size_t)AW * AH, &lay,
                     ca1, &font, &sheet, &ro);
    md_draw_sequential(&ss, (size_t)AW * AH, base, (size_t)AW * AH, &lay,
                       ca1, &font, &sheet, &ro);
    CHECK(memcmp(got, seq, (size_t)AW * AH) == 0);
    /* hand pixel facts                                               */
    CHECK(got[A_RY * AW + 8] == 0x91);       /* 'A' row 0             */
    CHECK(got[(A_RY + 1) * AW + 10] == 0x95);
    CHECK(got[(A_RY + 1) * AW + 9] == 0x5A); /* the hole: panel shows */
    CHECK(got[A_RY * AW + 11] == 0x81);      /* 'B'                   */
    CHECK(got[(A_RY + 2) * AW + 8] == 0x81); /* line 1 'B'            */
    CHECK(got[(A_RY + 4) * AW + 8] == 0xA1); /* line 2 'C'            */
    CHECK(got[(A_RY + 4) * AW + 11] == 0xA4);
    CHECK(got[(A_RY + 1) * AW + 13] == 0x5A); /* right of line 0: pure
                                               * panel                 */
    uint32_t a1_fnv = fnv1a(got, (size_t)AW * AH);
    CHECK(a1_fnv != base_fnv);

    /* A2a: separators around a break + trailing spaces at the end:
     * "AB B  C  " lays out EXACTLY like "AB B C"                     */
    const char *txt_a2 = "AB B  C  ";
    uint16_t ca2[16];
    size_t na2 = strlen(txt_a2);
    for (size_t i = 0; i < na2; i++) ca2[i] = (uint16_t)(uint8_t)txt_a2[i];
    md_layout lay2;
    CHECK(md_wrap(&font, &sheet, ca2, na2, A_RX, A_RY, 6, &ro, &lay2) == 0);
    CHECK(lay2.nlines == lay.nlines && lay2.nwords == lay.nwords);
    for (uint32_t l = 0; l < lay.nlines; l++) {
        CHECK(lay2.line[l].count == lay.line[l].count);
        CHECK(lay2.line[l].width == lay.line[l].width);
        CHECK(lay2.line[l].slice_len == lay.line[l].slice_len);
        CHECK(lay2.line[l].pen_y == lay.line[l].pen_y);
        for (uint32_t k = 0; k < lay.line[l].count; k++)
            CHECK(lay2.word[lay2.line[l].first + k].pen_x ==
                  lay.word[lay.line[l].first + k].pen_x);
    }
    md_draw_one_pass(&sg, (size_t)AW * AH, base, (size_t)AW * AH, &lay2,
                     ca2, &font, &sheet, &ro);
    CHECK(fnv1a(got, (size_t)AW * AH) == a1_fnv); /* pixel-identical  */

    /* A2b: interior multi-space advance ON one line: "AB  B" at w 9  */
    const char *txt_a2b = "AB  B";
    uint16_t ca2b[8];
    size_t na2b = strlen(txt_a2b);
    for (size_t i = 0; i < na2b; i++)
        ca2b[i] = (uint16_t)(uint8_t)txt_a2b[i];
    md_layout lay2b;
    CHECK(md_wrap(&font, &sheet, ca2b, na2b, A_RX, A_RY, 9, &ro,
                  &lay2b) == 0);
    CHECK(lay2b.nlines == 1 && lay2b.line[0].count == 2);
    CHECK(lay2b.line[0].slice_len == 5); /* both spaces in the slice  */
    CHECK(lay2b.line[0].width == 9);     /* 3 + 2 spaces + 2          */
    CHECK(lay2b.word[1].pen_x == A_RX + 5 + 2); /* after both spaces  */

    /* A3: empty text lays out 0 lines; hard-break empty line renders
     * nothing and consumes one advance                               */
    md_layout lay3;
    CHECK(md_wrap(&font, &sheet, ca1, 0, A_RX, A_RY, 6, &ro, &lay3) == 0);
    CHECK(lay3.nlines == 0 && lay3.max_width == 0 && lay3.needs_h == 0);
    const char *txt_a3 = "AB\n\nC";
    uint16_t ca3[8];
    size_t na3 = strlen(txt_a3);
    for (size_t i = 0; i < na3; i++) ca3[i] = (uint16_t)(uint8_t)txt_a3[i];
    CHECK(md_wrap(&font, &sheet, ca3, na3, A_RX, A_RY, 6, &ro, &lay3) == 0);
    CHECK(lay3.nlines == 3 && lay3.nwords == 2);
    CHECK(lay3.line[1].count == 0 && lay3.line[1].slice_len == 0);
    CHECK(lay3.line[1].label != NULL &&
          !strcmp(lay3.line[1].label, "empty"));
    CHECK(lay3.line[1].pen_y == A_RY + 2 && lay3.line[1].width == 0);
    CHECK(lay3.line[2].pen_y == A_RY + 4); /* the advance was consumed */
    md_draw_one_pass(&sg, (size_t)AW * AH, base, (size_t)AW * AH, &lay3,
                     ca3, &font, &sheet, &ro);
    md_draw_sequential(&ss, (size_t)AW * AH, base, (size_t)AW * AH, &lay3,
                       ca3, &font, &sheet, &ro);
    CHECK(memcmp(got, seq, (size_t)AW * AH) == 0);
    /* the empty line's band is pure panel                            */
    for (uint32_t x = 4; x < 60u; x++)
        CHECK(got[(A_RY + 2) * AW + x] == 0x5A);

    /* A4: OVERLONG WORD, honest label: "AB D" at w 8 — 'D' (9) gets
     * its own line, labeled overflow, NOT hard-broken                */
    const char *txt_a4 = "AB D";
    uint16_t ca4[8];
    size_t na4 = strlen(txt_a4);
    for (size_t i = 0; i < na4; i++) ca4[i] = (uint16_t)(uint8_t)txt_a4[i];
    md_layout lay4;
    CHECK(md_wrap(&font, &sheet, ca4, na4, A_RX, A_RY, 8, &ro, &lay4) == 0);
    CHECK(lay4.nlines == 2 && lay4.overflow == 1);
    CHECK(lay4.line[0].count == 1 && lay4.line[0].width == 5);
    CHECK(lay4.line[1].count == 1 && lay4.line[1].width == 9);
    CHECK(lay4.line[1].label != NULL &&
          !strcmp(lay4.line[1].label, "overflow"));
    CHECK(lay4.max_width == 9); /* rc width is wrapping-only here     */
    md_draw_one_pass(&sg, (size_t)AW * AH, base, (size_t)AW * AH, &lay4,
                     ca4, &font, &sheet, &ro);
    md_draw_sequential(&ss, (size_t)AW * AH, base, (size_t)AW * AH, &lay4,
                       ca4, &font, &sheet, &ro);
    CHECK(memcmp(got, seq, (size_t)AW * AH) == 0);
    /* 'D' paints 9 px from x 8..16 at row A_RY+2 — past rect w 8,
     * honestly reported, clipped only by the surface                */
    CHECK(got[(A_RY + 2) * AW + 8] == 0xB1);
    CHECK(got[(A_RY + 2) * AW + 16] == 0xB9); /* row 0 ends at x16    */
    CHECK(got[(A_RY + 3) * AW + 16] == 0xC3); /* row 1                */
    printf("multiline: A4 OVERLONG WORD label=overflow: word w=9 > rect "
           "w=8 placed alone on line 1 unbroken (LANE POLICY)\n");

    /* A5 + A6: the production DrawTextA body, consumed read-only.
     * Guest arena conventions per text_over_map_test.c.              */
    {
        d2r_memory *mem = d2r_mem_create(0x00100000u);
        CHECK(mem != NULL);
        const uint32_t HDC = 0x00020000u, A_STR = 0x00010000u,
                       A_RECT = 0x00010100u;
        d2r_user32_text_ctx ctx;
        uint8_t *dtc = (uint8_t *)malloc((size_t)AW * AH);
        d2r_surface s2;
        s2.w = AW; s2.h = AH; s2.pitch = AW; s2.indices = dtc;
        d2r_user32_text_ctx_init(&ctx, &font, &sheet, &s2,
                                 (size_t)AW * AH, scratch, sizeof scratch);
        CHECK(d2r_user32_text_attach(HDC, &ctx) == D2R_USER32_TEXT_OK);

        /* A5: DT_WORDBREAK is treated as ABSENT by the production
         * body: the full string on one line, FNV == the unwrapped
         * render, and DIFFERENT from the wrap layout's render       */
        memcpy(dtc, base, (size_t)AW * AH);
        for (size_t i = 0; i < na1; i++)
            d2r_store8(mem, A_STR + (uint32_t)i, (uint8_t)txt_a1[i], 0);
        d2r_store8(mem, A_STR + (uint32_t)na1, 0, 0);
        d2r_store32(mem, A_RECT, (uint32_t)A_RX, 0);
        d2r_store32(mem, A_RECT + 4u, (uint32_t)A_RY, 0);
        d2r_store32(mem, A_RECT + 8u, AW, 0);
        d2r_store32(mem, A_RECT + 12u, AH, 0);
        int rc = d2r_user32_text_draw_text_a(
            mem, HDC, A_STR, -1, A_RECT,
            D2R_DT_TOP | D2R_DT_LEFT | D2R_DT_WORDBREAK);
        CHECK(rc == (int)font.height); /* ONE line                    */
        uint32_t wb_fnv = fnv1a(dtc, (size_t)AW * AH);
        /* the unwrapped reference: whole string at (A_RX, A_RY)      */
        memcpy(dtc, base, (size_t)AW * AH);
        CHECK(d2r_font_raster_text(&s2, (size_t)AW * AH, &font, &sheet,
                                   ca1, na1, A_RX, A_RY, &ro,
                                   NULL) == D2R_FONT_RASTER_OK);
        uint32_t unwrap_fnv = fnv1a(dtc, (size_t)AW * AH);
        CHECK(wb_fnv == unwrap_fnv);
        CHECK(wb_fnv != a1_fnv); /* the body did NOT wrap            */
        printf("multiline: A5 production DrawTextA DT_WORDBREAK == "
               "unwrapped single line (fnv %08x, wrapped would be %08x)"
               ": the body ignores the flag — wrap stays harness-side\n",
               wb_fnv, a1_fnv);

        /* A6: DT_CALCRECT reports the UNWRAPPED width (11 > rect w 6
         * — the fact that forces the wrap) and a 1-line height      */
        d2r_store32(mem, A_RECT, (uint32_t)A_RX, 0);
        d2r_store32(mem, A_RECT + 4u, (uint32_t)A_RY, 0);
        d2r_store32(mem, A_RECT + 8u, (uint32_t)(A_RX + 6), 0);
        d2r_store32(mem, A_RECT + 12u, (uint32_t)(A_RY + 6), 0);
        rc = d2r_user32_text_draw_text_a(mem, HDC, A_STR, -1, A_RECT,
                                         D2R_DT_CALCRECT | D2R_DT_TOP |
                                             D2R_DT_LEFT);
        CHECK(rc == (int)font.height);
        long full_w = md_measure(&font, &sheet, ca1, na1, &ro);
        CHECK(full_w == 13);
        CHECK((int32_t)d2r_load32(mem, A_RECT + 8u, 0) ==
              A_RX + 13); /* right = left + unwrapped width            */
        CHECK((int32_t)d2r_load32(mem, A_RECT + 12u, 0) ==
              A_RY + 2); /* bottom = top + 1 line                     */
        CHECK(full_w > 6); /* unwrapped exceeds the wrap rect         */
        CHECK(lay.needs_h == 6); /* the wrap: 3 lines * 2              */
        printf("multiline: A6 CALCRECT unwrapped w=13 > rect w=6, h=1 "
               "line; wrap layout: 3 lines, needs_h=6, max line w=5\n");

        d2r_user32_text_detach(HDC);
        d2r_user32_text_reset();
        free(dtc);
        d2r_mem_destroy(mem);
    }

    /* authored PPM round-trip of the A1 wrap                         */
    if (outdir) {
        char path[512];
        CHECK(snprintf(path, sizeof path, "%s/multiline_authored.ppm",
                       outdir) < (int)sizeof path);
        md_draw_one_pass(&sg, (size_t)AW * AH, base, (size_t)AW * AH,
                         &lay, ca1, &font, &sheet, &ro);
        uint8_t *rgb3 = index_to_rgb3(got, (size_t)AW * AH);
        CHECK(rgb3 != NULL);
        uint32_t ppm_fnv = 0;
        CHECK(write_ppm(path, rgb3, AW, AH, &ppm_fnv) == 0);
        CHECK(ppm_fnv == ppm_file_fnv(AW, AH, rgb3));
        uint32_t rw = 0, rh = 0;
        uint8_t *back = read_ppm_channel(path, &rw, &rh, 0);
        CHECK(back != NULL && rw == AW && rh == AH);
        CHECK(memcmp(back, got, (size_t)AW * AH) == 0);
        free(back);
        free(rgb3);
    }
    printf("multiline: authored tier OK (3-line wrap verified, base "
           "%08x, wrapped %08x)\n", base_fnv, a1_fnv);

    free(got);
    free(seq);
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
 * 2. REAL tier (opt-in): two real multi-line TBL blocks wrapped over
 * real UI panels on the real town render.
 * ------------------------------------------------------------------ */

#define TW 1616u
#define TH 968u
#define TOWN_VIEW_X (-672)
#define TOWN_VIEW_Y (-64)
#define PIN_TOWN_INDEX 0xa700482du
/* The RGB pin of THIS lane's baseline (town + both panels) == the
 * ui_panel_compose sibling PIN_COMBINED_RGB_FNV. (The panels-free town
 * RGB pin db0743e9 lives in town_palette/text-over-map; this baseline
 * carries the panels, so the combined pin is the honest one here.) */
#define PIN_BASELINE_RGB 0xd983d735u
#define PIN_TOWN_PX    1342110l
#define PIN_TBL_COUNT  5391u
#define PIN_MENU_DECODE_FNV 0x82c5ff85u
#define PIN_CTRL_DECODE_FNV 0xb369fdbcu
#define PIN_COMBINED_INDEX_FNV 0xfdef2ecdu
#define MENU_X 748u /* (1616-120)/2, ui_panel_compose sibling          */
#define MENU_Y 436u /* (968-96)/2                                       */
#define CTRL_X 40u
#define CTRL_Y 824u /* 968-104-40                                       */
#define FONT16_FRAME_PIN_STR "6bf39c0a0a9010ff"
#define FONT_REL "data/local/font/latin"
#define SCRATCH_CAP 8192u
#define HDC_BASE    0x00020000u
#define ARENA       0x00100000u
#define A_STR       0x00010000u
#define A_RECT      0x00010100u

/* This lane's rects: block A over menupanel, block B over ctrlpnl7
 * (8 px inside each panel), overflow demo = block A squeezed to w 12. */
#define RECT_A_X 756
#define RECT_A_Y 444
#define RECT_A_W 104u
#define RECT_B_X 48
#define RECT_B_Y 832
#define RECT_B_W 100u
#define RECT_OVF_W 12u

/* This lane's pins (run-001, gcc == clang): record numbers are the
 * deterministic selection (first printable-ASCII values wrapping to
 * >= 3 clean lines and <= 8 — the panel-fit bound — at each rect, B
 * searched after A). TOWN_PLUS_PANELS_RGB == ui_panel_compose's
 * PIN_COMBINED_RGB_FNV (this lane's baseline carries the panels). */
#define PIN_SEL_A 720u
#define PIN_SEL_B 730u
#define PIN_BLK_A 0xa7a46664u
#define PIN_BLK_B 0xdbc77881u
#define PIN_OVF   0x6eefce43u
#define PIN_SHOW_INDEX 0x19a16fecu
#define PIN_SHOW_RGB   0x96b16cfdu
#define PIN_SHOW_PPM   0x844ec3fau

typedef struct {
    d2r_font_tbl font;
    d2r_dc6 sheet;
    uint8_t *tbuf, *dbuf;
} real_font;

/* One wrapped block, full verification stack. Returns the one-pass
 * surface FNV. */
static uint32_t run_block(const char *block, const uint16_t *codes,
                          size_t n, int32_t rx, int32_t ry, uint32_t rw,
                          uint32_t want_lines, const uint8_t *baseline,
                          const real_font *rf, d2r_memory *mem,
                          uint32_t hdc, uint8_t *scratch,
                          const char *outdir, const char *table_name,
                          const char *ppm_name, uint32_t pin_fnv) {
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
    size_t npix = (size_t)TW * TH;

    /* layout + wrap-break table                                      */
    md_layout lay;
    CHECK(md_wrap(&rf->font, &rf->sheet, codes, n, rx, ry, rw, &ro,
                  &lay) == 0);
    CHECK(lay.nlines >= want_lines);
    CHECK(lay.needs_h == (long)lay.nlines * (long)rf->font.height);
    long maxw = 0;
    for (uint32_t l = 0; l < lay.nlines; l++) {
        CHECK(lay.line[l].count >= 1); /* real blocks: no empty lines */
        if (lay.line[l].width > maxw) maxw = lay.line[l].width;
        CHECK(lay.line[l].width <= (long)rw || lay.overflow > 0);
    }
    CHECK(maxw == lay.max_width);
    char tpath[512];
    CHECK(snprintf(tpath, sizeof tpath, "%s/%s", outdir, table_name) <
          (int)sizeof tpath);
    FILE *tf = fopen(tpath, "w");
    CHECK(tf != NULL);
    md_dump_table(&lay, codes, block, tf);
    CHECK(fclose(tf) == 0);
    printf("block %s: %zu codes -> %u lines, %u words, max_w=%ld, "
           "needs_h=%ld, overflow=%u (table %s)\n", block, n, lay.nlines,
           lay.nwords, lay.max_width, lay.needs_h, lay.overflow,
           table_name);

    /* one-pass vs sequential line-by-line compose                    */
    uint8_t *got = (uint8_t *)malloc(npix);
    uint8_t *seq = (uint8_t *)malloc(npix);
    CHECK(got && seq);
    d2r_surface sg, ss;
    sg.w = TW; sg.h = TH; sg.pitch = TW; sg.indices = got;
    ss.w = TW; ss.h = TH; ss.pitch = TW; ss.indices = seq;
    md_draw_one_pass(&sg, npix, baseline, npix, &lay, codes, &rf->font,
                     &rf->sheet, &ro);
    md_draw_sequential(&ss, npix, baseline, npix, &lay, codes, &rf->font,
                       &rf->sheet, &ro);
    CHECK(memcmp(got, seq, npix) == 0);
    uint32_t blk_fnv = fnv1a(got, npix);

    /* PPM write + read-back + per-line probes + exhaustive truth     */
    char ppath[512];
    CHECK(snprintf(ppath, sizeof ppath, "%s/%s", outdir, ppm_name) <
          (int)sizeof ppath);
    uint8_t *rgb3 = index_to_rgb3(got, npix);
    CHECK(rgb3 != NULL);
    uint32_t ppm_fnv = 0;
    CHECK(write_ppm(ppath, rgb3, TW, TH, &ppm_fnv) == 0);
    CHECK(ppm_fnv == ppm_file_fnv(TW, TH, rgb3));
    free(rgb3);
    uint32_t rw32 = 0, rh32 = 0;
    uint8_t *back = read_ppm_channel(ppath, &rw32, &rh32, 0);
    CHECK(back != NULL && rw32 == TW && rh32 == TH);
    CHECK(memcmp(back, got, npix) == 0);

    md_writer_map wm;
    md_writer_build(&wm, TW, TH, &lay, codes, &rf->font, &rf->sheet,
                    scratch, SCRATCH_CAP);
    md_probe probes[MD_PROBES_PER_LINE];
    for (uint32_t l = 0; l < lay.nlines; l++) {
        uint32_t np = md_line_probes(&lay, l, &wm, codes, &rf->font,
                                     &rf->sheet, scratch, SCRATCH_CAP,
                                     probes);
        CHECK(np >= MD_PROBES_PER_LINE); /* evidence bar per line     */
        for (uint32_t p = 0; p < np; p++) {
            uint8_t gotpx = back[(size_t)probes[p].y * TW +
                                 (size_t)probes[p].x];
            if (gotpx != probes[p].want) {
                fprintf(stderr, "probe mismatch block=%s line=%u px=%u: "
                                "(%d,%d) got %02x want %02x\n", block, l,
                        p, probes[p].x, probes[p].y, gotpx,
                        probes[p].want);
            }
            CHECK(gotpx == probes[p].want);
        }
        printf("block %s line %u (%s): %u probe pixels verified in PPM "
               "read-back (pen_y=%d w=%ld)\n", block, l,
               lay.line[l].label, np, lay.line[l].pen_y,
               lay.line[l].width);
    }
    /* exhaustive: whole surface vs writer map + baseline             */
    size_t bad = 0, outside = 0;
    for (size_t i = 0; i < npix; i++) {
        if (wm.ink[i])
            bad += (back[i] != (wm.writer[i] >= 0 ? wm.wpx[i]
                                                  : baseline[i]));
        else
            outside += (back[i] != baseline[i]);
    }
    CHECK(bad == 0);
    CHECK(outside == 0);
    md_writer_free(&wm);
    free(back);

    /* rc/FNV cross-check: per-line guest DrawTextA (production body)
     * composes to the SAME FNV; each line returns the font height    */
    {
        uint8_t *dtc = (uint8_t *)malloc(npix);
        CHECK(dtc != NULL);
        memcpy(dtc, baseline, npix);
        d2r_surface s2;
        s2.w = TW; s2.h = TH; s2.pitch = TW; s2.indices = dtc;
        d2r_user32_text_ctx ctx;
        d2r_user32_text_ctx_init(&ctx, &rf->font, &rf->sheet, &s2, npix,
                                 scratch, SCRATCH_CAP);
        CHECK(d2r_user32_text_attach(hdc, &ctx) == D2R_USER32_TEXT_OK);
        long rc_sum = 0;
        for (uint32_t l = 0; l < lay.nlines; l++) {
            const md_line *L = &lay.line[l];
            if (!L->slice_len) continue; /* the empty-line row: the
                                          * guest body fails 0 on an
                                          * empty string (stub parity);
                                          * real blocks have none     */
            for (size_t j = 0; j < L->slice_len; j++)
                d2r_store8(mem, A_STR + (uint32_t)j,
                           (uint8_t)codes[L->slice_start + j], 0);
            d2r_store8(mem, A_STR + (uint32_t)L->slice_len, 0, 0);
            d2r_store32(mem, A_RECT, (uint32_t)rx, 0);
            d2r_store32(mem, A_RECT + 4u, (uint32_t)L->pen_y, 0);
            d2r_store32(mem, A_RECT + 8u, TW, 0);
            d2r_store32(mem, A_RECT + 12u, TH, 0);
            int drc = d2r_user32_text_draw_text_a(
                mem, hdc, A_STR, -1, A_RECT, D2R_DT_TOP | D2R_DT_LEFT);
            CHECK(drc == (int)rf->font.height);
            rc_sum += drc;
        }
        CHECK(rc_sum == lay.needs_h);
        uint32_t dfnv = fnv1a(dtc, npix);
        CHECK(dfnv == blk_fnv);
        printf("block %s: per-line DrawTextA rc sum %ld == wrap "
               "needs_h, FNV %08x == one-pass (cross-check OK)\n", block,
               rc_sum, dfnv);
        /* CALCRECT contrast (context still attached): the UNWRAPPED
         * width vs the wrap rect                                   */
        for (size_t j = 0; j < n; j++)
            d2r_store8(mem, A_STR + (uint32_t)j, (uint8_t)codes[j], 0);
        d2r_store8(mem, A_STR + (uint32_t)n, 0, 0);
        d2r_store32(mem, A_RECT, (uint32_t)rx, 0);
        d2r_store32(mem, A_RECT + 4u, (uint32_t)ry, 0);
        d2r_store32(mem, A_RECT + 8u, (uint32_t)(rx + (int32_t)rw), 0);
        d2r_store32(mem, A_RECT + 12u, (uint32_t)(ry + 40), 0);
        int crc = d2r_user32_text_draw_text_a(
            mem, hdc, A_STR, -1, A_RECT,
            D2R_DT_CALCRECT | D2R_DT_TOP | D2R_DT_LEFT);
        CHECK(crc == (int)rf->font.height); /* unwrapped: 1 line     */
        int32_t calcrect_w =
            (int32_t)d2r_load32(mem, A_RECT + 8u, 0) - rx;
        CHECK(calcrect_w > 0);
        printf("block %s: CALCRECT unwrapped w=%d vs wrap rect w=%u "
               "(the fact that forces %u line breaks)\n", block,
               calcrect_w, rw, lay.nlines - 1u);
        if (!lay.overflow) CHECK((long)calcrect_w > (long)rw);
        d2r_user32_text_detach(hdc);
        free(dtc);
    }

    PIN_U32(block, blk_fnv, pin_fnv);
    free(got);
    free(seq);
    return blk_fnv;
}

static int smoke_real(int argc, char **argv) {
    if (argc < 14) {
        fprintf(stderr, "usage: %s REAL <outdir> <DS1> <pal.dat|-> "
                        "<PL2|-> <string.tbl> <fontdir> <floor.dt1> "
                        "<fence.dt1> <objects.dt1> <trees.dt1> "
                        "<menupanel.DC6> <ctrlpnl7.DC6>\n",
                argv[0]);
        return 2;
    }
    const char *outdir = argv[2];
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "smoke: mkdir %s: %s\n", outdir, strerror(errno));
        return 2;
    }

    /* ---- real town compose (sibling geometry + pins) -------------- */
    uint8_t *ds1_bytes = NULL;
    size_t ds1_len = 0;
    d2r_ds1 map;
    int rc = d2r_ds1_from_file(&map, argv[3], &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[3],
               d2r_ds1_errstr(rc));
        printf("multiline smoke: SKIP (no real evidence this run)\n");
        return 0;
    }
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    d2r_dt1 parsed[16];
    const d2r_dt1 *sets[16];
    uint8_t *set_bytes[16];
    size_t set_lens[16];
    uint32_t nsets = 4, total_tiles = 0;
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        rc = d2r_dt1_from_file(&parsed[s], argv[8 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            printf("smoke: %s: %s — staging absent, SKIP\n", argv[8 + s],
                   d2r_dt1_errstr(rc));
            printf("multiline smoke: SKIP (no real evidence this run)\n");
            free(ds1_bytes);
            return 0;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md    */

    /* real panels: parse + decode + structural facts (sibling pins)  */
    d2r_dc6 menu_dc, ctrl_dc;
    uint8_t *menu_bytes = NULL, *ctrl_bytes = NULL;
    size_t menu_len = 0, ctrl_len = 0;
    rc = d2r_dc6_from_file(&menu_dc, argv[12], &menu_bytes, &menu_len);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[12],
               d2r_dc6_errstr(rc));
        printf("multiline smoke: SKIP (no real evidence this run)\n");
        free(ds1_bytes);
        return 0;
    }
    rc = d2r_dc6_from_file(&ctrl_dc, argv[13], &ctrl_bytes, &ctrl_len);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[13],
               d2r_dc6_errstr(rc));
        printf("multiline smoke: SKIP (no real evidence this run)\n");
        d2r_dc6_free(&menu_dc);
        free(menu_bytes);
        free(ctrl_bytes);
        free(ds1_bytes);
        return 0;
    }
    CHECK(menu_dc.directions * menu_dc.frames_per_direction == 1);
    const d2r_dc6_frame *mf = &menu_dc.frames[0];
    CHECK(mf->width == 120 && mf->height == 96);
    uint8_t *menu_px = (uint8_t *)malloc((size_t)mf->width * mf->height);
    CHECK(menu_px != NULL);
    CHECK(d2r_dc6_decode_frame(&menu_dc, 0, menu_px,
                               (size_t)mf->width * mf->height) ==
          (long)((size_t)mf->width * mf->height));
    uint32_t menu_zeros = 0;
    uint8_t menu_seen[256] = { 0 };
    for (uint32_t i = 0; i < mf->width * mf->height; i++) {
        if (!menu_px[i]) menu_zeros++;
        menu_seen[menu_px[i]] = 1;
    }
    uint32_t menu_distinct = 0;
    for (int i = 0; i < 256; i++) menu_distinct += menu_seen[i] != 0;
    CHECK(menu_zeros == 0);   /* fully opaque (sibling fact)          */
    CHECK(menu_distinct == 87);
    PIN_U32("MENU_DECODE_FNV", fnv1a(menu_px, (size_t)mf->width *
                                     mf->height),
            PIN_MENU_DECODE_FNV);

    CHECK(ctrl_dc.directions * ctrl_dc.frames_per_direction == 6);
    const d2r_dc6_frame *cf = &ctrl_dc.frames[0];
    CHECK(cf->width == 117 && cf->height == 104);
    uint8_t *ctrl_px = (uint8_t *)malloc((size_t)cf->width * cf->height);
    CHECK(ctrl_px != NULL);
    CHECK(d2r_dc6_decode_frame(&ctrl_dc, 0, ctrl_px,
                               (size_t)cf->width * cf->height) ==
          (long)((size_t)cf->width * cf->height));
    uint32_t ctrl_zeros = 0;
    for (uint32_t i = 0; i < cf->width * cf->height; i++)
        if (!ctrl_px[i]) ctrl_zeros++;
    CHECK(ctrl_zeros == 5031); /* sibling fact                        */
    PIN_U32("CTRL_DECODE_FNV", fnv1a(ctrl_px, (size_t)cf->width *
                                     cf->height),
            PIN_CTRL_DECODE_FNV);

    /* town baseline + panels: sequential painter order (sibling)     */
    size_t npix = (size_t)TW * TH;
    uint8_t *baseline = (uint8_t *)calloc(npix, 1);
    uint8_t *scratch = (uint8_t *)malloc(SCRATCH_CAP);
    CHECK(baseline != NULL && scratch != NULL);
    d2r_surface town;
    town.w = TW; town.h = TH; town.pitch = TW; town.indices = baseline;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = TOWN_VIEW_X;
    o.view_y = TOWN_VIEW_Y;
    d2r_map_compose_stats st;
    CHECK(d2r_map_compose_multi(&map, sets, nsets, &town, npix, &o,
                                &st) == PIN_TOWN_PX);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    PIN_U32("TOWN_INDEX", fnv1a(baseline, npix), PIN_TOWN_INDEX);
    d2r_raster_blit_options bopt;
    memset(&bopt, 0, sizeof bopt);
    bopt.transparent = 1;
    bopt.transparent_index = 0;
    d2r_surface menu_s, ctrl_s;
    menu_s.w = mf->width; menu_s.h = mf->height; menu_s.pitch = mf->width;
    menu_s.indices = menu_px;
    ctrl_s.w = cf->width; ctrl_s.h = cf->height; ctrl_s.pitch = cf->width;
    ctrl_s.indices = ctrl_px;
    d2r_raster_rect menu_all = { 0, 0, mf->width, mf->height };
    d2r_raster_rect ctrl_all = { 0, 0, cf->width, cf->height };
    CHECK(d2r_raster_blit(&town, npix, (int32_t)MENU_X, (int32_t)MENU_Y,
                          &menu_s, (size_t)mf->width * mf->height,
                          &menu_all, &bopt) == 0);
    CHECK(d2r_raster_blit(&town, npix, (int32_t)CTRL_X, (int32_t)CTRL_Y,
                          &ctrl_s, (size_t)cf->width * cf->height,
                          &ctrl_all, &bopt) == 0);
    PIN_U32("TOWN_PLUS_PANELS", fnv1a(baseline, npix),
            PIN_COMBINED_INDEX_FNV); /* == ui_panel_compose sibling   */
    /* determinism: recompose + reblit from scratch, byte-identical   */
    {
        uint8_t *again = (uint8_t *)calloc(npix, 1);
        CHECK(again != NULL);
        d2r_surface t2;
        t2.w = TW; t2.h = TH; t2.pitch = TW; t2.indices = again;
        CHECK(d2r_map_compose_multi(&map, sets, nsets, &t2, npix, &o,
                                    NULL) == PIN_TOWN_PX);
        CHECK(d2r_raster_blit(&t2, npix, (int32_t)MENU_X,
                              (int32_t)MENU_Y, &menu_s,
                              (size_t)mf->width * mf->height, &menu_all,
                              &bopt) == 0);
        CHECK(d2r_raster_blit(&t2, npix, (int32_t)CTRL_X,
                              (int32_t)CTRL_Y, &ctrl_s,
                              (size_t)cf->width * cf->height, &ctrl_all,
                              &bopt) == 0);
        CHECK(memcmp(again, baseline, npix) == 0);
        free(again);
    }

    /* ---- the real font16 pair + structural facts ------------------ */
    real_font rf;
    char path[512];
    size_t tlen = 0, dlen = 0;
    CHECK(snprintf(path, sizeof path, "%s/%s/font16.tbl", argv[7],
                   FONT_REL) < (int)sizeof path);
    rf.tbuf = slurp(path, &tlen);
    CHECK(snprintf(path, sizeof path, "%s/%s/font16.DC6", argv[7],
                   FONT_REL) < (int)sizeof path);
    rf.dbuf = slurp(path, &dlen);
    if (rf.tbuf == NULL || rf.dbuf == NULL) {
        printf("smoke: %s: font16 staging absent, SKIP\n", argv[7]);
        printf("multiline smoke: SKIP (no real evidence this run)\n");
        free(ctrl_px);
        free(menu_px);
        free(ctrl_bytes);
        free(menu_bytes);
        free(baseline);
        for (uint32_t s = 0; s < nsets; s++) {
            d2r_dt1_free(&parsed[s]);
            free(set_bytes[s]);
        }
        d2r_ds1_free(&map);
        free(ds1_bytes);
        return 0;
    }
    CHECK(d2r_font_tbl_open(&rf.font, rf.tbuf, tlen) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&rf.sheet, rf.dbuf, dlen) == D2R_DC6_OK);
    CHECK(rf.font.glyph_count == 256 && rf.font.height == 10);
    CHECK(rf.sheet.frame_count == 256);
    for (uint32_t i = 0; i < 256u; i++) {
        d2r_font_glyph fg, gl;
        CHECK(d2r_font_tbl_at(&rf.font, i, &fg) == D2R_FONT_TBL_OK);
        CHECK(fg.code == i && fg.frame == i && fg.present == 1);
        CHECK(d2r_font_tbl_lookup(&rf.font, (uint16_t)i, &gl) ==
              D2R_FONT_TBL_OK);
        CHECK(gl.width == fg.width && gl.frame == fg.frame);
        CHECK(rf.sheet.frames[i].width == 14 &&
              rf.sheet.frames[i].height == 16);
    }
    /* frame-decode pin (cross-lane: FONT_REAL_PAIR.md run-001)       */
    {
        uint64_t fh = 0xcbf29ce484222325ull;
        uint8_t *canvas = (uint8_t *)malloc(14u * 16u);
        CHECK(canvas != NULL);
        for (uint32_t i = 0; i < 256u; i++) {
            CHECK(d2r_dc6_decode_frame(&rf.sheet, i, canvas,
                                       14u * 16u) == (long)(14 * 16));
            fh = fnv1a64(canvas, 14u * 16u, fh);
        }
        free(canvas);
        char pin[17];
        CHECK(snprintf(pin, sizeof pin, "%016llx",
                       (unsigned long long)fh) == 16);
        CHECK(strcmp(pin, FONT16_FRAME_PIN_STR) == 0);
        printf("real font16: hdrH=10 cell=14x16 frames_fnv=%s (pin OK)\n",
               pin);
    }
    /* the wrap design assumption: the space frame is fully transparent
     * (verified in the lane probe; re-asserted here on every run)    */
    {
        d2r_font_glyph fg;
        CHECK(d2r_font_tbl_lookup(&rf.font, MD_SPACE, &fg) ==
              D2R_FONT_TBL_OK);
        uint8_t sp[14u * 16u];
        CHECK(d2r_dc6_decode_frame(&rf.sheet, fg.frame, sp,
                                   sizeof sp) == (long)sizeof sp);
        for (size_t i = 0; i < sizeof sp; i++) CHECK(sp[i] == 0);
    }

    /* ---- deterministic real-block selection from the ENG TBL ------ */
    size_t tbl_len = 0;
    uint8_t *tbl_bytes = slurp(argv[6], &tbl_len);
    if (tbl_bytes == NULL) {
        printf("smoke: %s: read failed — SKIP\n", argv[6]);
        printf("multiline smoke: SKIP (no real evidence this run)\n");
        free(rf.tbuf);
        free(rf.dbuf);
        free(ctrl_px);
        free(menu_px);
        free(ctrl_bytes);
        free(menu_bytes);
        free(baseline);
        for (uint32_t s = 0; s < nsets; s++) {
            d2r_dt1_free(&parsed[s]);
            free(set_bytes[s]);
        }
        d2r_ds1_free(&map);
        free(ds1_bytes);
        return 0;
    }
    d2r_tbl tbl;
    CHECK(d2r_tbl_open(&tbl, tbl_bytes, tbl_len) == D2R_TBL_OK);
    PIN_U32_DEC("TBL_COUNT", d2r_tbl_count(&tbl), PIN_TBL_COUNT);

    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
    uint32_t sel_a = 0, sel_b = 0;
    uint16_t codes_a[320], codes_b[320], scan[320];
    size_t na = 0, nb = 0;
    uint32_t count = d2r_tbl_count(&tbl);
    for (uint32_t i = 0; i < count && (!sel_a || !sel_b); i++) {
        uint32_t record = 0, vlen = 0;
        const char *key = NULL, *value = NULL;
        if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) !=
            D2R_TBL_OK)
            continue;
        if (vlen < 32u || vlen > 300u) continue;
        uint32_t j;
        for (j = 0; j < vlen; j++)
            if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E)
                break;
        if (j < vlen) continue; /* printable ASCII only               */
        size_t nc = vlen < 320u ? vlen : 320u;
        for (size_t k = 0; k < nc; k++)
            scan[k] = (uint16_t)(uint8_t)value[k];
        md_layout try;
        if (!sel_a) {
            CHECK(md_wrap(&rf.font, &rf.sheet, scan, nc, RECT_A_X,
                          RECT_A_Y, RECT_A_W, &ro, &try) == 0);
            if (try.nlines >= 3 && try.nlines <= 8 &&
                try.overflow == 0 && try.nwords <= MD_MAX_WORDS) {
                uint32_t ok = 1;
                for (uint32_t l = 0; l < try.nlines; l++)
                    if (try.line[l].count < 1 ||
                        try.line[l].width > (long)RECT_A_W)
                        ok = 0;
                if (ok) {
                    sel_a = record;
                    na = nc;
                    memcpy(codes_a, scan, nc * sizeof scan[0]);
                    continue;
                }
            }
        } else if (!sel_b) {
            CHECK(md_wrap(&rf.font, &rf.sheet, scan, nc, RECT_B_X,
                          RECT_B_Y, RECT_B_W, &ro, &try) == 0);
            if (try.nlines >= 3 && try.nlines <= 8 &&
                try.overflow == 0 && try.nwords <= MD_MAX_WORDS) {
                uint32_t ok = 1;
                for (uint32_t l = 0; l < try.nlines; l++)
                    if (try.line[l].count < 1 ||
                        try.line[l].width > (long)RECT_B_W)
                        ok = 0;
                if (ok) {
                    sel_b = record;
                    nb = nc;
                    memcpy(codes_b, scan, nc * sizeof scan[0]);
                }
            }
        }
    }
    CHECK(sel_a != 0 && sel_b != 0);
    PIN_U32_DEC("SEL_A_RECORD", sel_a, PIN_SEL_A);
    PIN_U32_DEC("SEL_B_RECORD", sel_b, PIN_SEL_B);
    printf("real selection: block A record %u (%zu codes, rect "
           "%d,%d w %u), block B record %u (%zu codes, rect %d,%d w "
           "%u)\n", sel_a, na, RECT_A_X, RECT_A_Y, RECT_A_W, sel_b, nb,
           RECT_B_X, RECT_B_Y, RECT_B_W);

    /* ---- the two real multi-line blocks over their panels --------- */
    d2r_memory *mem = d2r_mem_create(ARENA);
    CHECK(mem != NULL);
    uint32_t fnv_a = run_block("A", codes_a, na, RECT_A_X, RECT_A_Y,
                               RECT_A_W, 3, baseline, &rf, mem,
                               HDC_BASE, scratch, outdir,
                               "wrap_table_A.txt", "block_A_index.ppm",
                               PIN_BLK_A);
    uint32_t fnv_b = run_block("B", codes_b, nb, RECT_B_X, RECT_B_Y,
                               RECT_B_W, 3, baseline, &rf, mem,
                               HDC_BASE + 4u, scratch, outdir,
                               "wrap_table_B.txt", "block_B_index.ppm",
                               PIN_BLK_B);
    CHECK(fnv_a != fnv_b);

    /* honest edge case on REAL bytes: block A squeezed to rect w 12 —
     * most words then exceed the whole rect width (font16 words run
     * 10..40+ px) and MUST land the overflow label, unbroken         */
    uint32_t fnv_ovf = run_block("OVF", codes_a, na, RECT_A_X, RECT_A_Y,
                                 RECT_OVF_W, 3, baseline, &rf, mem,
                                 HDC_BASE + 8u, scratch, outdir,
                                 "wrap_table_overflow.txt",
                                 "overflow_rect_index.ppm", PIN_OVF);
    printf("block OVF: honest overflow demonstration done (FNV "
           "%08x; see wrap_table_overflow.txt labels)\n", fnv_ovf);

    /* ---- showcase: both blocks on one town+panels frame, ACT1 ---- */
    {
        uint8_t *show = (uint8_t *)malloc(npix);
        CHECK(show != NULL);
        d2r_surface ss2;
        ss2.w = TW; ss2.h = TH; ss2.pitch = TW; ss2.indices = show;
        md_layout la, lb;
        CHECK(md_wrap(&rf.font, &rf.sheet, codes_a, na, RECT_A_X,
                      RECT_A_Y, RECT_A_W, &ro, &la) == 0);
        CHECK(md_wrap(&rf.font, &rf.sheet, codes_b, nb, RECT_B_X,
                      RECT_B_Y, RECT_B_W, &ro, &lb) == 0);
        md_draw_one_pass(&ss2, npix, baseline, npix, &la, codes_a,
                         &rf.font, &rf.sheet, &ro);
        md_draw_one_pass(&ss2, npix, show, npix, &lb, codes_b, &rf.font,
                         &rf.sheet, &ro);
        uint32_t show_fnv = fnv1a(show, npix);
        PIN_U32("SHOW_INDEX", show_fnv, PIN_SHOW_INDEX);
        CHECK(show_fnv != fnv_a && show_fnv != fnv_b);

        d2r_palette pal;
        int have_pal = 0;
        if (strcmp(argv[4], "-") != 0) {
            CHECK(d2r_pal_from_dat_file(&pal, argv[4]) == D2R_PAL_OK);
            have_pal = 1;
        }
        if (strcmp(argv[5], "-") != 0) { /* PL2 base == pal.dat pin    */
            d2r_pl2 pl2;
            uint8_t *pl2_bytes = NULL;
            size_t pl2_len = 0;
            CHECK(d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes,
                                    &pl2_len) == D2R_PAL_OK);
            CHECK(pl2_len == D2R_PL2_SIZE);
            d2r_palette base2;
            CHECK(d2r_pl2_base_palette(&pl2, &base2) == D2R_PAL_OK);
            if (!have_pal) {
                pal = base2;
                have_pal = 1;
            } else {
                CHECK(memcmp(pal.c, base2.c, sizeof pal.c) == 0);
            }
            free(pl2_bytes);
        }
        CHECK(have_pal);
        /* town-baseline RGB pin (pal.dat == PL2 base, sibling)       */
        {
            uint32_t *rgb0 = (uint32_t *)malloc(npix * sizeof *rgb0);
            CHECK(rgb0 != NULL);
            d2r_palette_apply(&pal, baseline, rgb0, npix);
            PIN_U32("BASELINE_RGB",
                    fnv1a((uint8_t *)rgb0, npix * sizeof *rgb0),
                    PIN_BASELINE_RGB);
            free(rgb0);
        }
        uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
        CHECK(rgb != NULL);
        d2r_palette_apply(&pal, show, rgb, npix);
        uint32_t rgb_fnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
        PIN_U32("SHOW_RGB", rgb_fnv, PIN_SHOW_RGB);
        CHECK(snprintf(path, sizeof path, "%s/multiline_town_panels.ppm",
                       outdir) < (int)sizeof path);
        uint8_t *rgb3 = rgb32_to_rgb3(rgb, npix);
        CHECK(rgb3 != NULL);
        uint32_t ppm_fnv = 0;
        CHECK(write_ppm(path, rgb3, TW, TH, &ppm_fnv) == 0);
        PIN_U32("SHOW_PPM", ppm_fnv, PIN_SHOW_PPM);
        CHECK(ppm_fnv == ppm_file_fnv(TW, TH, rgb3));
        free(rgb3);
        /* read the RGB PPM back: every pixel == pal.c[show index]
         * (mismatch-counted pure-LUT check)                         */
        uint32_t rwd = 0, rht = 0;
        uint8_t *rch = read_ppm_channel(path, &rwd, &rht, 0);
        uint8_t *gch = read_ppm_channel(path, &rwd, &rht, 1);
        uint8_t *bch = read_ppm_channel(path, &rwd, &rht, 2);
        CHECK(rch && gch && bch && rwd == TW && rht == TH);
        size_t bad = 0;
        for (size_t i = 0; i < npix; i++) {
            if (rch[i] != d2r_rgba_r(pal.c[show[i]]) ||
                gch[i] != d2r_rgba_g(pal.c[show[i]]) ||
                bch[i] != d2r_rgba_b(pal.c[show[i]]))
                bad++;
        }
        CHECK(bad == 0);
        free(rch);
        free(gch);
        free(bch);
        printf("real showcase: index_fnv=%08x rgb_fnv=%08x ppm_fnv=%08x "
               "(2 wrapped blocks over 2 real panels on the real town, "
               "ACT1 palette, read-back pure-LUT)\n", show_fnv, rgb_fnv,
               ppm_fnv);
        free(rgb);
        free(show);
    }

    d2r_user32_text_reset();
    d2r_mem_destroy(mem);
    d2r_dc6_free(&rf.sheet);
    d2r_dc6_free(&menu_dc);
    d2r_dc6_free(&ctrl_dc);
    free(scratch);
    free(tbl_bytes);
    free(rf.tbuf);
    free(rf.dbuf);
    free(ctrl_px);
    free(menu_px);
    free(ctrl_bytes);
    free(menu_bytes);
    free(baseline);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("multiline smoke: OK (%d checks)\n", g_checks);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_authored(argc >= 2 ? argv[1] : NULL);
    printf("multiline_drawtext: PASS (%d checks)\n", g_checks);
    return 0;
}
