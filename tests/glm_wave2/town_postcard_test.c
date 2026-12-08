/* town_postcard_test.c — ONE composed frame: real map + real PL2 shade
 * + real monster sprite + real TBL text + real UI panels (wave 44
 * glm2-town-postcard, the wave's integration gate).
 *
 * Wave-44 lane-test convention (docs/fleet/outbox/glm2-town-palette-check.md):
 * lives under tests/glm_wave2/, NOT under the `make runtime` wildcard.
 * Build & run directly (20-module link set = the four composition
 * lanes' modules):
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/town_postcard_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
 *     runtime/src/tbl.c runtime/src/font_tbl.c runtime/src/dc6.c \
 *     runtime/src/font_raster.c runtime/src/address_space.c \
 *     runtime/src/user32_text_adapters.c runtime/src/user32shim.c \
 *     runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *     runtime/src/pe_image.c
 *   ./out [authored-outdir]
 *
 * REAL tier (opt-in; SKIPs when the READ-ONLY staging is absent; PPMs
 * under build/ only — never any Blizzard bytes in git):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat> <ACT1/Pal.PL2> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> \
 *        <MPLA...DC6> <MPRA...DC6> <MPTR...DC6> \
 *        <menupanel.DC6> <ctrlpnl7.DC6> <ENG/string.tbl> <font-root>
 *
 *   <font-root> holds font16.tbl / font16.DC6 directly.
 *
 * PAINTER ORDER (stated lane policy, asserted by construction):
 *
 *     1. map      d2r_map_compose_multi  (the world; all else draws over)
 *     2. shade    whole-surface PL2 light LUT, NORMAL/total policy — world
 *                 light is a property of the terrain, applied before
 *                 actors draw (L12; per-unit light tables are a separate
 *                 system we do NOT claim)
 *     3. sprite   MP unit canvas (TR,LA,RA stack) blitted skip-0 at the
 *                 sprite-over-map anchor — units stand ON the ground
 *     4. text     real string.tbl records through font_raster (+ the
 *                 guest DrawTextA body) — world-space labels
 *     5. panels   menupanel + ctrlpnl7 blitted skip-0 LAST — UI is
 *                 topmost; text sits UNDER panels because the in-game
 *                 ESC menu is modal and covers the field when opened
 *                 (our policy choice, not a binary-side claim)
 *
 * VERIFICATION (mission gate):
 *  - final frame per-pixel == sequential hand recomposition in that
 *    order (whole 1616x968 memcmp), where the hand path re-decodes
 *    every sprite/text/panel layer independently and paints with its
 *    own loops (production blitters NOT reused);
 *  - >= 16 probe pixels per layer read back from the final PPM (map,
 *    sprite, text, panel topmost-writer classes + sprite/text/panel
 *    hole subclasses + the text-under-panel occlusion class);
 *  - FNV pins for the frame and every intermediate stage, cross-lane
 *    interlocks enforced (town a700482d, PL2 L12 0f2b379a, sprite
 *    decodes/canvas, panel decodes, font frames, sibling text pins);
 *  - the pl2 identity-LUT trick: level 31 == identity, so the full
 *    pipeline at L31 must equal the same pipeline with the shade stage
 *    skipped byte-for-byte, and stage 1 must equal the plain town;
 *  - rerun byte-identical (in-process x2 + separate processes), gcc ==
 *    clang, ASan/UBSan clean.
 *
 * Honesty: pixel truth is intra-pipeline (final == hand-compose of
 * independently decoded layers, PPM round-trips, probe read-backs)
 * plus cross-lane pin interlocks — NOT vs the original renderer.
 * Panel placement and walk position are LANE POLICY (documented).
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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (CHECK + vec + FNV + PPM, sibling convention)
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

static void vec_zero(vec *v, size_t n) {
    uint8_t zeros[64] = { 0 };
    while (n) {
        size_t k = n < sizeof zeros ? n : sizeof zeros;
        vec_put(v, zeros, k);
        n -= k;
    }
}

/* FNV-1a 32-bit (surface/file evidence hash, sibling convention). */
static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* FNV-1a 64-bit chained over decoded frame pixels (FONT_REAL_PAIR). */
static uint64_t fnv1a64(const uint8_t *p, size_t n, uint64_t h) {
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

/* Pin discovery/enforcement: a 0 pin prints and gets filled in; a
 * nonzero pin is enforced (pl2_shade_blit convention). */
static void check_pin(uint32_t fnv, uint32_t pin, const char *name) {
    if (pin == 0u) {
        printf("  pin-discovery %s = %08x\n", name, fnv);
        return;
    }
    CHECK(fnv == pin);
}

static void *xcalloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    if (p == NULL) {
        fprintf(stderr, "out of memory (%zu x %zu)\n", n, sz);
        exit(1);
    }
    return p;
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

/* PPM I/O (P6, RGB). */
static int write_ppm(const char *path, const uint8_t *rgb3, uint32_t w,
                     uint32_t h, uint32_t *file_fnv) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    char hdr[40];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", w, h);
    if (hl < 0 || fprintf(f, "%s", hdr) != hl) {
        fclose(f);
        return -1;
    }
    uint32_t fnv = 2166136261u;
    for (int i = 0; i < hl; i++) {
        fnv ^= (uint8_t)hdr[i];
        fnv *= 16777619u;
    }
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = rgb3 + (size_t)y * w * 3u;
        if (fwrite(row, 1, (size_t)w * 3u, f) != (size_t)w * 3u) {
            fclose(f);
            return -1;
        }
        for (size_t i = 0; i < (size_t)w * 3u; i++) {
            fnv ^= row[i];
            fnv *= 16777619u;
        }
    }
    if (fclose(f) != 0) return -1;
    *file_fnv = fnv;
    return 0;
}

static uint8_t *rgb32_to_rgb3(const uint32_t *rgb32, size_t npix) {
    uint8_t *p = (uint8_t *)malloc(npix * 3u);
    CHECK(p != NULL);
    for (size_t i = 0; i < npix; i++) {
        p[i * 3u + 0] = d2r_rgba_r(rgb32[i]);
        p[i * 3u + 1] = d2r_rgba_g(rgb32[i]);
        p[i * 3u + 2] = d2r_rgba_b(rgb32[i]);
    }
    return p;
}

/* Read a P6 PPM back to interleaved RGB (NULL on any mismatch). */
static uint8_t *read_ppm_rgb3(const char *path, uint32_t *w, uint32_t *h) {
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
    if (!payload || fread(payload, 1, npix * 3u, f) != npix * 3u) {
        free(payload);
        fclose(f);
        return NULL;
    }
    fclose(f);
    return payload;
}

/* ------------------------------------------------------------------ *
 * Byte-exact fixture encoders (sibling-test copies; authored tier)
 * ------------------------------------------------------------------ */

typedef struct { int16_t x, y; int16_t format; const uint8_t *data;
                 uint32_t len; } test_block;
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
    CHECK(tile_bh != NULL);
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
                      uint32_t nwalls, const uint32_t *floor_words,
                      uint32_t nfloors, const uint32_t *shadow_words) {
    size_t cells = (size_t)w * h;
    /* version, w-1, h-1, act, substitution type, file count          */
    {
        const int32_t hdr[6] = { 18, (int32_t)w - 1, (int32_t)h - 1, 0, 0,
                                 0 };
        for (int i = 0; i < 6; i++)
            vec_u32(f, (uint32_t)hdr[i]); /* LE i32 == LE u32 pattern   */
    }
    vec_u32(f, nwalls);
    vec_u32(f, nfloors);
    for (uint32_t s = 0; s < nwalls; s++) {
        for (size_t k = 0; k < cells; k++)
            vec_u32(f, wall_words[s * cells + k]);
        for (size_t k = 0; k < cells; k++)
            vec_u32(f, orient_words[s * cells + k]);
    }
    for (uint32_t s = 0; s < nfloors; s++)
        for (size_t k = 0; k < cells; k++)
            vec_u32(f, floor_words[s * cells + k]);
    for (size_t k = 0; k < cells; k++) vec_u32(f, shadow_words[k]);
    vec_u32(f, 0); /* object count; v18 npc count absent -> 0         */
}

static uint32_t word(uint32_t prop1, uint32_t seq, uint32_t style,
                     uint32_t hidden) {
    return prop1 | (seq << 8) | (style << 20) | (hidden << 31);
}

/* Authored font fixture encoder (font_real_render layout). */
static void build_font_tbl(vec *out, uint8_t height, uint8_t width,
                           const uint16_t *codes, const uint8_t *adv,
                           const uint8_t *gh, uint32_t n) {
    uint8_t hdr[6] = { 0x01, 0x00, 0x00, 0x00, 0x00, 0x01 };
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

static void rle_line(vec *v, const uint8_t *row, uint32_t w) {
    uint32_t x = 0;
    while (x < w) {
        if (row[x] == 0) {
            uint32_t run = 0;
            while (x + run < w && row[x + run] == 0 && run < 0x7F) run++;
            uint8_t b = (uint8_t)(0x80u | run);
            vec_put(v, &b, 1);
            x += run;
        } else {
            uint32_t run = 0;
            while (x + run < w && row[x + run] != 0 && run < 0x7F) run++;
            uint8_t b = (uint8_t)run;
            vec_put(v, &b, 1);
            vec_put(v, row + x, run);
            x += run;
        }
    }
    uint8_t eol = 0x80;
    vec_put(v, &eol, 1);
}

typedef struct { uint32_t flipped, w, h; int32_t ox, oy; const uint8_t *img; }
    test_frame;

static void build_dc6(vec *out, const test_frame *fr, uint32_t nframes) {
    vec data = { NULL, 0, 0 };
    long *data_at = (long *)calloc(nframes, sizeof(long));
    CHECK(data_at != NULL);

    vec head = { NULL, 0, 0 };
    vec_u32(&head, 6);    /* version                                   */
    vec_u32(&head, 1);    /* flags                                     */
    vec_u32(&head, 1);    /* encoding                                  */
    vec_u32(&head, 0);    /* termination                               */
    vec_u32(&head, 1);    /* directions                                */
    vec_u32(&head, nframes);
    const uint32_t ptr_table_at = head.len;
    for (uint32_t i = 0; i < nframes; i++) vec_u32(&head, 0); /* patched */

    for (uint32_t i = 0; i < nframes; i++) {
        data_at[i] = (long)data.len;
        vec_u32(&data, fr[i].flipped);
        vec_u32(&data, fr[i].w);
        vec_u32(&data, fr[i].h);
        vec_u32(&data, (uint32_t)fr[i].ox);
        vec_u32(&data, (uint32_t)fr[i].oy);
        vec_u32(&data, 0);  /* unknown                                   */
        vec_u32(&data, 0);  /* next block                                */
        long count_at = (long)data.len;
        vec_u32(&data, 0);  /* length patched                            */
        long rle_at = (long)data.len;
        if (fr[i].flipped) {
            for (uint32_t y = 0; y < fr[i].h; y++)
                rle_line(&data, fr[i].img + (size_t)y * fr[i].w, fr[i].w);
        } else {
            for (long y = (long)fr[i].h - 1; y >= 0; y--)
                rle_line(&data, fr[i].img + (size_t)y * fr[i].w, fr[i].w);
        }
        put_u32(data.buf + count_at, (uint32_t)((long)data.len - rle_at));
        vec_put(&data, "\0\0\0", 3); /* frame terminator                 */
    }

    vec_put(out, head.buf, head.len);
    for (uint32_t i = 0; i < nframes; i++) {
        uint32_t p = (uint32_t)(head.len + data_at[i]);
        put_u32(out->buf + ptr_table_at + (size_t)i * 4, p);
    }
    vec_put(out, data.buf, data.len);
    free(head.buf);
    free(data.buf);
    free(data_at);
}

/* ------------------------------------------------------------------ *
 * The shade blit (lane-local, per PL2_SHADE_BLIT; promotion into
 * runtime/ is that lane's PROPOSAL 1).
 * ------------------------------------------------------------------ */

static long shade_blit_normal(uint8_t *dst, const uint8_t *src, size_t n,
                              const uint8_t *lut) {
    for (size_t i = 0; i < n; i++) dst[i] = lut[src[i]];
    return (long)n;
}

/* ------------------------------------------------------------------ *
 * The hand recomposition: independent paint loops in the DOCUMENTED
 * painter order. Production blitters are NOT reused — every layer is
 * painted from its own (independently decoded) canvas with the loops
 * below, and the writer bookkeeping doubles as the probe classifier.
 * ------------------------------------------------------------------ */

typedef struct { const uint8_t *px; uint32_t w, h; int32_t x, y; } hand_layer;
typedef struct { const uint16_t *codes; uint32_t n; int32_t x, y; } hand_text;

/* Walk the glyph rects: ink mask + per-px topmost opaque glyph value
 * (later glyphs overwrite earlier ink; real font cells are wider than
 * the advance). Independent of d2r_font_raster_text. */
static void text_walk(uint8_t *ink, uint8_t *twp, uint32_t W, uint32_t H,
                      const hand_text *texts, size_t nt,
                      const d2r_font_tbl *font, const d2r_dc6 *sheet,
                      uint8_t *scratch, size_t scap) {
    memset(ink, 0, (size_t)W * H);
    memset(twp, 0, (size_t)W * H);
    for (size_t t = 0; t < nt; t++) {
        long pen = texts[t].x;
        for (uint32_t k = 0; k < texts[t].n; k++) {
            d2r_font_glyph g;
            CHECK(d2r_font_tbl_lookup(font, texts[t].codes[k], &g) ==
                  D2R_FONT_TBL_OK);
            CHECK(g.present == 1 && g.frame < sheet->frame_count);
            const uint32_t fw = sheet->frames[g.frame].width;
            const uint32_t fh = sheet->frames[g.frame].height;
            CHECK(d2r_dc6_decode_frame(sheet, g.frame, scratch, scap) ==
                  (long)(fw * fh));
            for (uint32_t yy = 0; yy < fh; yy++)
                for (uint32_t xx = 0; xx < fw; xx++) {
                    uint8_t v = scratch[yy * fw + xx];
                    int64_t X = (int64_t)pen + (int64_t)xx;
                    int64_t Y = (int64_t)texts[t].y + (int64_t)yy;
                    if (X < 0 || Y < 0 || X >= (int64_t)W || Y >= (int64_t)H)
                        continue;
                    size_t o = (size_t)Y * W + (size_t)X;
                    ink[o] = 1;
                    if (v != 0) twp[o] = v; /* later opaque ink wins      */
                }
            pen += g.width;
        }
    }
}

/* Painter order: map -> shade -> sprite -> text -> panels. Flags flip
 * the order for the order-sensitivity proofs (the production frame is
 * the documented order; the flips must NOT reproduce it). */
static void hand_compose(uint8_t *dst, int8_t *writer, uint8_t *wpx,
                         uint32_t W, uint32_t H, const uint8_t *base,
                         const uint8_t *lut, int shade_after_sprite,
                         int panels_first, const hand_layer *sprites,
                         size_t ns, const hand_text *texts, size_t ntx,
                         const hand_layer *panels, size_t np,
                         const d2r_font_tbl *font, const d2r_dc6 *sheet,
                         uint8_t *scratch, size_t scap) {
    size_t npix = (size_t)W * H;
    memcpy(dst, base, npix);
    if (writer) memset(writer, 0, npix); /* 0 = map (shade is a map op)  */
    if (wpx) memset(wpx, 0, npix);
    if (lut && !shade_after_sprite)      /* stage 2: world light first   */
        for (size_t i = 0; i < npix; i++) dst[i] = lut[dst[i]];
    for (size_t s = 0; s < ns; s++) {    /* stage 3: sprites, given order */
        const hand_layer *L = &sprites[s];
        for (uint32_t y = 0; y < L->h; y++)
            for (uint32_t x = 0; x < L->w; x++) {
                uint8_t v = L->px[y * L->w + x];
                int64_t X = (int64_t)L->x + (int64_t)x;
                int64_t Y = (int64_t)L->y + (int64_t)y;
                if (v == 0 || X < 0 || Y < 0 || X >= (int64_t)W ||
                    Y >= (int64_t)H)
                    continue;
                size_t o = (size_t)Y * W + (size_t)X;
                dst[o] = v;
                if (writer) writer[o] = 1;
                if (wpx) wpx[o] = v;
            }
    }
    if (lut && shade_after_sprite) {     /* FLIP: shade over the sprites */
        for (size_t i = 0; i < npix; i++) dst[i] = lut[dst[i]];
        if (writer) memset(writer, 0, npix);
        if (wpx) memset(wpx, 0, npix);
    }
    uint8_t *ink = NULL, *twp = NULL;
    if (ntx) {
        ink = (uint8_t *)xcalloc(npix, 1);
        twp = (uint8_t *)xcalloc(npix, 1);
        text_walk(ink, twp, W, H, texts, ntx, font, sheet, scratch, scap);
    }
    if (!panels_first) {                 /* stage 4 then 5 (documented)  */
        if (twp)
            for (size_t i = 0; i < npix; i++)
                if (twp[i]) {
                    dst[i] = twp[i];
                    if (writer) writer[i] = 2;
                    if (wpx) wpx[i] = twp[i];
                }
        for (size_t p = 0; p < np; p++) {
            const hand_layer *L = &panels[p];
            for (uint32_t y = 0; y < L->h; y++)
                for (uint32_t x = 0; x < L->w; x++) {
                    uint8_t v = L->px[y * L->w + x];
                    int64_t X = (int64_t)L->x + (int64_t)x;
                    int64_t Y = (int64_t)L->y + (int64_t)y;
                    if (v == 0 || X < 0 || Y < 0 || X >= (int64_t)W ||
                        Y >= (int64_t)H)
                        continue;
                    size_t o = (size_t)Y * W + (size_t)X;
                    dst[o] = v;
                    if (writer) writer[o] = 3;
                    if (wpx) wpx[o] = v;
                }
        }
    } else {                             /* FLIP: panels before text     */
        for (size_t p = 0; p < np; p++) {
            const hand_layer *L = &panels[p];
            for (uint32_t y = 0; y < L->h; y++)
                for (uint32_t x = 0; x < L->w; x++) {
                    uint8_t v = L->px[y * L->w + x];
                    int64_t X = (int64_t)L->x + (int64_t)x;
                    int64_t Y = (int64_t)L->y + (int64_t)y;
                    if (v == 0 || X < 0 || Y < 0 || X >= (int64_t)W ||
                        Y >= (int64_t)H)
                        continue;
                    dst[(size_t)Y * W + (size_t)X] = v;
                }
        }
        if (twp)
            for (size_t i = 0; i < npix; i++)
                if (twp[i]) dst[i] = twp[i];
    }
    free(ink);
    free(twp);
}

static long diff_count(const uint8_t *a, const uint8_t *b, size_t n) {
    long d = 0;
    for (size_t i = 0; i < n; i++) d += (a[i] != b[i]);
    return d;
}

/* ------------------------------------------------------------------ *
 * Probe builder/classifier: per-layer probe pixels with wants derived
 * from the LAYER's own canvas (not from the composed frame), then
 * checked against the FINAL PPM read back from disk.
 * ------------------------------------------------------------------ */

typedef enum {
    PR_MAP = 0,      /* topmost writer = shaded map                    */
    PR_SPRITE,       /* topmost writer = sprite ink                    */
    PR_TEXT,         /* topmost writer = text ink                      */
    PR_PANEL,       /* topmost writer = panel ink                      */
    PR_SPR_HOLE,     /* sprite-rect hole revealing the shaded map      */
    PR_TEXT_HOLE,    /* glyph hole revealing map-or-sprite             */
    PR_PANEL_HOLE,   /* panel hole revealing map-or-sprite-or-text     */
    PR_TEXT_COVERED, /* text ink occluded by a panel (text UNDER panel)*/
    PR_CLASS_COUNT
} probe_class;

typedef struct { uint32_t x, y; uint32_t want; } probe;

#define PROBE_CAP 64
typedef struct {
    probe list[PR_CLASS_COUNT][PROBE_CAP];
    uint32_t n[PR_CLASS_COUNT];
} probe_set;

static void probe_set_init(probe_set *ps) { memset(ps, 0, sizeof *ps); }

static void probe_push(probe_set *ps, probe_class c, uint32_t x, uint32_t y,
                       uint32_t want) {
    if (ps->n[c] < PROBE_CAP)
        ps->list[c][ps->n[c]++] = (probe){ x, y, want };
}

static int in_layer(int32_t xi, int32_t yi, const hand_layer *L) {
    return xi >= L->x && yi >= L->y && xi < L->x + (int32_t)L->w &&
           yi < L->y + (int32_t)L->h;
}

/* Classify every pixel; keep the first PROBE_CAP of each class. */
static void build_probes(probe_set *ps, uint32_t W, uint32_t H,
                         const uint8_t *s0, const uint8_t *lut,
                         const d2r_palette *pal, const hand_layer *unit,
                         const uint8_t *ink, const uint8_t *twp,
                         const hand_layer *panels, size_t np) {
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            size_t i = (size_t)y * W + x;
            /* PPM probes compare RGB only (palette entries carry alpha) */
            uint32_t shaded = pal->c[lut[s0[i]]] & 0xFFFFFFu;
            uint8_t upx = 0;
            int in_unit = unit && in_layer((int32_t)x, (int32_t)y, unit);
            if (in_unit)
                upx = unit->px[(size_t)(y - (uint32_t)unit->y) * unit->w +
                               (x - (uint32_t)unit->x)];
            int panel_op = 0, panel_tr = 0;
            uint8_t panel_px = 0;
            for (size_t p = 0; p < np; p++) {
                const hand_layer *L = &panels[p];
                if (in_layer((int32_t)x, (int32_t)y, L)) {
                    uint8_t v = L->px[(size_t)(y - (uint32_t)L->y) * L->w +
                                      (x - (uint32_t)L->x)];
                    if (v != 0) { panel_op = 1; panel_px = v; }
                    else panel_tr = 1;
                }
            }
            if (panel_op) {
                probe_push(ps, PR_PANEL, x, y,
                           pal->c[panel_px] & 0xFFFFFFu);
                if (ink[i] && twp[i])
                    probe_push(ps, PR_TEXT_COVERED, x, y,
                               pal->c[panel_px] & 0xFFFFFFu);
                continue; /* panel ink is topmost; nothing under shows   */
            }
            if (twp[i]) {
                probe_push(ps, PR_TEXT, x, y, pal->c[twp[i]] & 0xFFFFFFu);
                continue;
            }
            if (ink[i] && !twp[i]) {
                /* glyph hole: reveals what is under the text — the
                 * sprite where the unit has ink, else the shaded map   */
                uint32_t under = (in_unit && upx != 0)
                                     ? pal->c[upx] & 0xFFFFFFu
                                     : shaded;
                probe_push(ps, PR_TEXT_HOLE, x, y, under);
                continue;
            }
            if (in_unit && upx != 0) {
                probe_push(ps, PR_SPRITE, x, y,
                           pal->c[upx] & 0xFFFFFFu);
                continue;
            }
            if (in_unit && upx == 0) {
                probe_push(ps, PR_SPR_HOLE, x, y, shaded);
                continue;
            }
            if (panel_tr)
                probe_push(ps, PR_PANEL_HOLE, x, y, shaded);
            else
                probe_push(ps, PR_MAP, x, y, shaded);
        }
    }
}

static uint32_t check_probe_class(const probe_set *ps, probe_class c,
                                  uint32_t min_n, const uint8_t *back,
                                  uint32_t W, const char *name) {
    uint32_t bad = 0;
    for (uint32_t k = 0; k < ps->n[c]; k++) {
        const probe *q = &ps->list[c][k];
        size_t o = ((size_t)q->y * W + q->x) * 3u;
        uint32_t got = (uint32_t)back[o] | ((uint32_t)back[o + 1] << 8) |
                       ((uint32_t)back[o + 2] << 16);
        if (got != q->want) bad++;
    }
    CHECK(bad == 0);
    CHECK(ps->n[c] >= min_n);
    printf("  probes %-15s %2u px match from the final PPM (min %u)\n",
           name, ps->n[c], min_n);
    return ps->n[c];
}

/* ================================================================== *
 * 1. AUTHORED tier: the whole painter-order pipeline on authored
 *    fixtures, exact bytes, order flips, probes, determinism.
 * ================================================================== */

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

/* Authored baseline == the text_over_map authored town (cross-lane). */
#define PIN_AUTH_BASE 0x18f35459u

#define A_LEVEL 20 /* authored light level (31 == identity checked too) */

/* Sprite 14x11, offsets (2,3), anchor (10,18) -> dst (8,4). 4x4 hole
 * block (fully visible) + 8 scattered holes = 22 holes. */
static const uint8_t spr_img[14 * 11] = {
    0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0x00,
    0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0x00,
    0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE0, 0xE1, 0xE2, 0xE3,
    0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE,
    0xEF, 0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9,
    0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF, 0x90, 0x91, 0x92, 0x93, 0x94,
    0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9B, 0x9C, 0x9D, 0x9E, 0x9F,
    0xA0, 0xA1, 0xA2, 0xA3, 0x00, 0x00, 0x00, 0x00, 0xA4, 0xA5, 0xA6,
    0xA7, 0xA8, 0xA9, 0xAA, 0x00, 0x00, 0x00, 0x00, 0xAB, 0xAC, 0xAD,
    0xAE, 0xAF, 0xB0, 0xB1, 0x00, 0x00, 0x00, 0x00, 0xB2, 0xB3, 0xB4,
    0xB5, 0xB6, 0xB7, 0xB8, 0x00, 0x00, 0x00, 0x00, 0xB9, 0xBA, 0xBB,
};
#define SPR_W 14u
#define SPR_H 11u
#define SPR_OX 2
#define SPR_OY 3
#define SPR_ANCHOR_X 10
#define SPR_ANCHOR_Y 18

/* Glyphs A/B/C: 6x5 frames, advances 3/2/3, plenty of ink AND holes. */
static const uint8_t frame_a[30] = {
    0x91, 0x92, 0x93, 0x94, 0x95, 0x96,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x97, 0x98, 0x99, 0x9A, 0x9B, 0x9C,
    0x9D, 0x9E, 0x9F, 0x00, 0xA0, 0x00,
    0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6,
};
static const uint8_t frame_b[30] = {
    0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC,
    0xAD, 0xAE, 0xAF, 0xB0, 0xB1, 0xB2,
    0xB3, 0x00, 0x00, 0x00, 0xB4, 0x00,
    0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA,
    0xBB, 0x00, 0xBC, 0x00, 0xBD, 0x00,
};
static const uint8_t frame_c[30] = {
    0xBE, 0xBF, 0xC0, 0xC1, 0xC2, 0xC3,
    0xC4, 0x00, 0x00, 0x00, 0xC5, 0xC6,
    0xC7, 0xC8, 0xC9, 0xCA, 0xCB, 0xCC,
    0xCD, 0x00, 0x00, 0xCE, 0x00, 0xCF,
    0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5,
};
#define AG_W 6u
#define AG_H 5u
#define A_PEN_X 10
#define A_PEN_Y 6

/* panelA 8x6 (2x2 window + 4 scattered holes = 8) at (12,4) over the
 * sprite AND the text; panelB 8x7 (3x3 window + 3 scattered = 12) at
 * (48,22) over open shaded map. */
static const uint8_t panel_a[48] = {
    0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE0,
    0xE1, 0xE2, 0x00, 0x00, 0xE3, 0xE4, 0xE5, 0xE6,
    0xE7, 0xE8, 0x00, 0x00, 0xE9, 0xEA, 0xEB, 0xEC,
    0xED, 0xEE, 0xEF, 0xF0, 0xF1, 0x00, 0xF2, 0xF3,
    0xF4, 0x00, 0xF5, 0xF6, 0xF7, 0xF8, 0x00, 0xF9,
    0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF, 0x80, 0x81,
};
static const uint8_t panel_b[56] = {
    0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x00,
    0x89, 0x8A, 0x00, 0x00, 0x00, 0x8B, 0x8C, 0x8D,
    0x8E, 0x8F, 0x00, 0x00, 0x00, 0x90, 0x91, 0x92,
    0x93, 0x94, 0x00, 0x00, 0x00, 0x95, 0x96, 0x97,
    0x98, 0x99, 0x9A, 0x9B, 0x9C, 0x9D, 0x9E, 0x9F,
    0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0x00,
    0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0x00, 0xAD,
};
#define PA_W 8u
#define PA_H 6u
#define PA_X 12
#define PA_Y 4
#define PB_W 8u
#define PB_H 7u
#define PB_X 48
#define PB_Y 22

/* This lane's authored pins (discovered run-001, gcc == clang). */
#define PIN_AUTH_PC_INDEX 0x819704c7u
#define PIN_AUTH_PC_RGB   0x0f022c89u

/* Deterministic authored palette (sibling convention). */
static void authored_palette(d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++) {
        uint8_t r = (uint8_t)(i * 7u + 13u);
        uint8_t g = (uint8_t)(255u - i);
        uint8_t b = (uint8_t)(i ^ 0x5Au);
        pal->c[i] = d2r_rgba_pack(r, g, b, 0xFF);
    }
}

/* Authored 443,175-byte PL2 fixture (pl2_shade_blit convention):
 * formula light LUTs (31 == identity, 0 == black), blend tables with
 * diagonal identity. Only the base palette + light block are used. */
static uint8_t *authored_pl2(void) {
    uint8_t *b = (uint8_t *)calloc(1, D2R_PL2_SIZE);
    CHECK(b != NULL);
    for (uint32_t i = 0; i < 256; i++) {
        b[i * 4 + 0] = (uint8_t)(i * 7u + 13u);
        b[i * 4 + 1] = (uint8_t)(255u - i);
        b[i * 4 + 2] = (uint8_t)(i ^ 0x5Au);
        b[i * 4 + 3] = 0;
    }
    for (uint32_t k = 0; k < 32; k++) {
        uint8_t *lut = b + 0x400u + k * 256u;
        for (uint32_t i = 0; i < 256; i++)
            lut[i] = (uint8_t)((i * k) / 31u);
    }
    for (uint32_t s = 0; s < 256; s++)
        for (uint32_t d = 0; d < 256; d++) {
            b[0x03500u + s * 256u + d] = (uint8_t)((s + 3u * d) / 4u);
            b[0x13500u + s * 256u + d] = (uint8_t)((s + d) / 2u);
            b[0x23500u + s * 256u + d] = (uint8_t)((3u * s + d) / 4u);
        }
    return b;
}

static void decode_fixture_dc6(d2r_dc6 *dc, vec *bytes, const test_frame *fr,
                               uint32_t nframes, uint32_t want_w,
                               uint32_t want_h, int32_t want_ox,
                               int32_t want_oy) {
    bytes->buf = NULL; bytes->len = 0; bytes->cap = 0;
    build_dc6(bytes, fr, nframes);
    CHECK(d2r_dc6_parse(dc, bytes->buf, bytes->len) == D2R_DC6_OK);
    CHECK(dc->frames[0].width == want_w && dc->frames[0].height == want_h);
    CHECK(dc->frames[0].offset_x == want_ox &&
          dc->frames[0].offset_y == want_oy);
}

static void test_authored(const char *outdir) {
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "authored: mkdir %s: %s\n", outdir, strerror(errno));
        exit(1);
    }

    /* composed 1x1 town: floor A only (text_over_map fixture)        */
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

    const size_t npix = (size_t)AW * AH;
    uint8_t *base = (uint8_t *)xcalloc(npix, 1);
    d2r_surface s0s;
    s0s.w = AW; s0s.h = AH; s0s.pitch = AW; s0s.indices = base;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    long n = d2r_map_compose(&map, &dt1, &s0s, npix, &o, NULL);
    CHECK(n == 9);
    CHECK(fnv1a(base, npix) == PIN_AUTH_BASE); /* cross-lane sibling  */

    /* authored PL2: API parse vs raw offsets; L31 identity fact      */
    uint8_t *pl2raw = authored_pl2();
    d2r_pl2 pl2;
    CHECK(d2r_pl2_parse(&pl2, pl2raw, D2R_PL2_SIZE) == D2R_PAL_OK);
    const uint8_t *lut20 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, A_LEVEL);
    CHECK(lut20 != NULL);
    CHECK(memcmp(lut20, pl2raw + 0x400u + A_LEVEL * 256u, 256) == 0);
    const uint8_t *lut31 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 31);
    CHECK(lut31 != NULL);
    for (uint32_t i = 0; i < 256; i++) CHECK(lut31[i] == (uint8_t)i);

    /* fixture layers through the production decoders                 */
    test_frame spr_fr = { 0, SPR_W, SPR_H, SPR_OX, SPR_OY, spr_img };
    d2r_dc6 spr_dc;
    vec spr_bytes;
    decode_fixture_dc6(&spr_dc, &spr_bytes, &spr_fr, 1, SPR_W, SPR_H,
                       SPR_OX, SPR_OY);
    uint8_t *spr_canvas = (uint8_t *)xcalloc(SPR_W * SPR_H, 1);
    CHECK(d2r_dc6_decode_frame(&spr_dc, 0, spr_canvas, SPR_W * SPR_H) ==
          (long)(SPR_W * SPR_H));
    CHECK(memcmp(spr_canvas, spr_img, SPR_W * SPR_H) == 0);

    const uint16_t codes[3] = { 0x41, 0x42, 0x43 };
    const uint8_t adv[3] = { 3, 2, 3 };
    const uint8_t gh[3] = { AG_H, AG_H, AG_H };
    vec t = { NULL, 0, 0 };
    build_font_tbl(&t, AG_H, AG_W, codes, adv, gh, 3);
    test_frame gfr[3] = {
        { 0, AG_W, AG_H, 0, 0, frame_a },
        { 0, AG_W, AG_H, 0, 0, frame_b },
        { 0, AG_W, AG_H, 0, 0, frame_c },
    };
    vec d = { NULL, 0, 0 };
    build_dc6(&d, gfr, 3);
    d2r_font_tbl font;
    d2r_dc6 sheet;
    CHECK(d2r_font_tbl_open(&font, t.buf, t.len) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&sheet, d.buf, d.len) == D2R_DC6_OK);
    CHECK(font.glyph_count == 3 && font.height == AG_H);

    test_frame pa_fr = { 0, PA_W, PA_H, 0, 0, panel_a };
    d2r_dc6 pa_dc;
    vec pa_bytes;
    decode_fixture_dc6(&pa_dc, &pa_bytes, &pa_fr, 1, PA_W, PA_H, 0, 0);
    uint8_t *pa_canvas = (uint8_t *)xcalloc(PA_W * PA_H, 1);
    CHECK(d2r_dc6_decode_frame(&pa_dc, 0, pa_canvas, PA_W * PA_H) ==
          (long)(PA_W * PA_H));
    test_frame pb_fr = { 0, PB_W, PB_H, 0, 0, panel_b };
    d2r_dc6 pb_dc;
    vec pb_bytes;
    decode_fixture_dc6(&pb_dc, &pb_bytes, &pb_fr, 1, PB_W, PB_H, 0, 0);
    uint8_t *pb_canvas = (uint8_t *)xcalloc(PB_W * PB_H, 1);
    CHECK(d2r_dc6_decode_frame(&pb_dc, 0, pb_canvas, PB_W * PB_H) ==
          (long)(PB_W * PB_H));

    /* hand-recompose inputs (shared by pipeline + hand path)         */
    hand_layer sprites[1] = {
        { spr_canvas, SPR_W, SPR_H, SPR_ANCHOR_X - SPR_OX,
          SPR_ANCHOR_Y - SPR_OY - (int32_t)SPR_H }
    };
    hand_text texts[1] = { { codes, 3, A_PEN_X, A_PEN_Y } };
    hand_layer panels[2] = {
        { pa_canvas, PA_W, PA_H, PA_X, PA_Y },
        { pb_canvas, PB_W, PB_H, PB_X, PB_Y },
    };

    /* ---- the pipeline: map -> shade -> sprite -> text -> panels --- */
    uint8_t *st[6];
    for (int i = 0; i < 6; i++) st[i] = (uint8_t *)xcalloc(npix, 1);
    d2r_surface swork;
    swork.w = AW; swork.h = AH; swork.pitch = AW;
    d2r_surface spr_s, pa_s, pb_s;
    spr_s.w = SPR_W; spr_s.h = SPR_H; spr_s.pitch = SPR_W;
    spr_s.indices = spr_canvas;
    pa_s.w = PA_W; pa_s.h = PA_H; pa_s.pitch = PA_W; pa_s.indices = pa_canvas;
    pb_s.w = PB_W; pb_s.h = PB_H; pb_s.pitch = PB_W; pb_s.indices = pb_canvas;
    uint8_t scratch[256];
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, sizeof scratch);
    d2r_font_raster_metrics mm;

    memcpy(st[0], base, npix); /* stage 0: the map                    */
    CHECK(shade_blit_normal(st[1], st[0], npix, lut20) ==
          (long)npix); /* stage 1: world light (whole surface, total)   */
    memcpy(st[2], st[1], npix); /* stage 2: the sprite (skip 0)      */
    swork.indices = st[2];
    CHECK(d2r_raster_blit(&swork, npix, sprites[0].x, sprites[0].y, &spr_s,
                          SPR_W * SPR_H,
                          &(d2r_raster_rect){ 0, 0, SPR_W, SPR_H },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    memcpy(st[3], st[2], npix); /* stage 3: the text                 */
    swork.indices = st[3];
    CHECK(d2r_font_raster_text(&swork, npix, &font, &sheet, codes, 3,
                               A_PEN_X, A_PEN_Y, &ro, &mm) ==
          D2R_FONT_RASTER_OK);
    CHECK(mm.cells == 3 && mm.misses == 0);
    memcpy(st[4], st[3], npix); /* stages 4/5: the panels            */
    swork.indices = st[4];
    CHECK(d2r_raster_blit(&swork, npix, PA_X, PA_Y, &pa_s, PA_W * PA_H,
                          &(d2r_raster_rect){ 0, 0, PA_W, PA_H },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    memcpy(st[5], st[4], npix);
    swork.indices = st[5];
    CHECK(d2r_raster_blit(&swork, npix, PB_X, PB_Y, &pb_s, PB_W * PB_H,
                          &(d2r_raster_rect){ 0, 0, PB_W, PB_H },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);

    /* hand recomposition in the documented order (own loops)         */
    uint8_t *hand = (uint8_t *)xcalloc(npix, 1);
    int8_t *writer = (int8_t *)xcalloc(npix, 1);
    uint8_t *wpx = (uint8_t *)xcalloc(npix, 1);
    hand_compose(hand, writer, wpx, AW, AH, base, lut20, 0, 0, sprites, 1,
                 texts, 1, panels, 2, &font, &sheet, scratch,
                 sizeof scratch);
    CHECK(diff_count(hand, st[5], npix) == 0);
    uint32_t auth_fnv = fnv1a(st[5], npix);
    check_pin(auth_fnv, PIN_AUTH_PC_INDEX, "authored postcard index");

    /* order flips must NOT reproduce the frame                       */
    uint8_t *flip = (uint8_t *)xcalloc(npix, 1);
    hand_compose(flip, NULL, NULL, AW, AH, base, lut20, 0, 1, sprites, 1,
                 texts, 1, panels, 2, &font, &sheet, scratch,
                 sizeof scratch); /* panels before text                */
    long d_tp = diff_count(flip, st[5], npix);
    CHECK(d_tp > 0);
    hand_compose(flip, NULL, NULL, AW, AH, base, lut20, 1, 0, sprites, 1,
                 texts, 1, panels, 2, &font, &sheet, scratch,
                 sizeof scratch); /* shade after the sprite            */
    long d_ss = diff_count(flip, st[5], npix);
    CHECK(d_ss > 0);
    printf("town_postcard authored: order flips differ (text/panels %ld "
           "px, shade/sprite %ld px)\n", d_tp, d_ss);

    /* authored identity-LUT trick: L31 stage == no shade at all      */
    {
        uint8_t *idst = (uint8_t *)xcalloc(npix, 1);
        CHECK(shade_blit_normal(idst, st[0], npix, lut31) == (long)npix);
        CHECK(memcmp(idst, st[0], npix) == 0);
        free(idst);
    }

    /* RGB + PPM + probes                                             */
    d2r_palette pal;
    authored_palette(&pal);
    uint32_t *rgb = (uint32_t *)xcalloc(npix, sizeof *rgb);
    d2r_palette_apply(&pal, st[5], rgb, npix);
    uint32_t rgb_fnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
    check_pin(rgb_fnv, PIN_AUTH_PC_RGB, "authored postcard rgb");

    uint8_t *rgb3 = rgb32_to_rgb3(rgb, npix);
    char path[512];
    CHECK(snprintf(path, sizeof path, "%s/authored_postcard.ppm", outdir) <
          (int)sizeof path);
    uint32_t ppm_fnv = 0;
    CHECK(write_ppm(path, rgb3, AW, AH, &ppm_fnv) == 0);
    uint32_t rw = 0, rh = 0;
    uint8_t *back = read_ppm_rgb3(path, &rw, &rh);
    CHECK(back != NULL && rw == AW && rh == AH);
    CHECK(memcmp(back, rgb3, npix * 3u) == 0);

    uint8_t *ink = (uint8_t *)xcalloc(npix, 1);
    uint8_t *twp2 = (uint8_t *)xcalloc(npix, 1);
    text_walk(ink, twp2, AW, AH, texts, 1, &font, &sheet, scratch,
              sizeof scratch);
    probe_set ps;
    probe_set_init(&ps);
    build_probes(&ps, AW, AH, base, lut20, &pal, &sprites[0], ink, twp2,
                 panels, 2);
    check_probe_class(&ps, PR_MAP, 16, back, AW, "map(shaded)");
    check_probe_class(&ps, PR_SPRITE, 16, back, AW, "sprite");
    check_probe_class(&ps, PR_TEXT, 16, back, AW, "text");
    check_probe_class(&ps, PR_PANEL, 16, back, AW, "panel");
    check_probe_class(&ps, PR_SPR_HOLE, 16, back, AW, "sprite-hole");
    check_probe_class(&ps, PR_PANEL_HOLE, 8, back, AW, "panel-hole");
    check_probe_class(&ps, PR_TEXT_COVERED, 1, back, AW, "txt-under-panel");
    /* authored text-hole count is fixture-bound (the B-glyph ink row
     * covers most of A's hole row); the >=16-per-class bar is met in
     * the REAL tier                                                     */
    check_probe_class(&ps, PR_TEXT_HOLE, 2, back, AW, "text-hole");

    /* determinism: whole authored pipeline again, byte-identical     */
    {
        uint8_t *s2b[6];
        for (int i = 0; i < 6; i++) s2b[i] = (uint8_t *)xcalloc(npix, 1);
        memcpy(s2b[0], base, npix);
        CHECK(shade_blit_normal(s2b[1], s2b[0], npix, lut20) == (long)npix);
        memcpy(s2b[2], s2b[1], npix);
        swork.indices = s2b[2];
        CHECK(d2r_raster_blit(&swork, npix, sprites[0].x, sprites[0].y,
                              &spr_s, SPR_W * SPR_H,
                              &(d2r_raster_rect){ 0, 0, SPR_W, SPR_H },
                              &(d2r_raster_blit_options){ 0, 1, 0 }) ==
              D2R_RASTER_OK);
        memcpy(s2b[3], s2b[2], npix);
        swork.indices = s2b[3];
        CHECK(d2r_font_raster_text(&swork, npix, &font, &sheet, codes, 3,
                                   A_PEN_X, A_PEN_Y, &ro, &mm) ==
              D2R_FONT_RASTER_OK);
        memcpy(s2b[4], s2b[3], npix);
        swork.indices = s2b[4];
        CHECK(d2r_raster_blit(&swork, npix, PA_X, PA_Y, &pa_s, PA_W * PA_H,
                              &(d2r_raster_rect){ 0, 0, PA_W, PA_H },
                              &(d2r_raster_blit_options){ 0, 1, 0 }) ==
              D2R_RASTER_OK);
        memcpy(s2b[5], s2b[4], npix);
        swork.indices = s2b[5];
        CHECK(d2r_raster_blit(&swork, npix, PB_X, PB_Y, &pb_s, PB_W * PB_H,
                              &(d2r_raster_rect){ 0, 0, PB_W, PB_H },
                              &(d2r_raster_blit_options){ 0, 1, 0 }) ==
              D2R_RASTER_OK);
        for (int i = 0; i < 6; i++) {
            CHECK(memcmp(s2b[i], st[i], npix) == 0);
            free(s2b[i]);
        }
    }

    /* hostile args (sibling convention)                              */
    CHECK(d2r_raster_blit(NULL, 0, 0, 0, &spr_s, SPR_W * SPR_H, NULL,
                          NULL) != D2R_RASTER_OK);
    CHECK(d2r_dc6_decode_frame(NULL, 0, spr_canvas, SPR_W * SPR_H) ==
          -D2R_DC6_ERR_ARG);

    free(back);
    free(rgb3);
    free(rgb);
    free(base);
    free(ink);
    free(twp2);
    free(flip);
    free(wpx);
    free(writer);
    free(hand);
    for (int i = 0; i < 6; i++) free(st[i]);
    free(pb_canvas);
    free(pa_canvas);
    free(spr_canvas);
    d2r_dc6_free(&pb_dc);
    d2r_dc6_free(&pa_dc);
    d2r_dc6_free(&sheet);
    d2r_dc6_free(&spr_dc);
    free(d.buf);
    free(t.buf);
    free(pl2raw);
    free(pb_bytes.buf);
    free(pa_bytes.buf);
    free(spr_bytes.buf);
    d2r_dt1_free(&dt1);
    d2r_ds1_free(&map);
    free(f.buf);
    free(g.buf);
    puts("town_postcard: authored painter-order pipeline (map->shade->"
         "sprite->text->panels) exact bytes, flips differ, probes OK");
}

/* ================================================================== *
 * 2. REAL tier: the postcard from the four landed lanes' real bytes.
 * ================================================================== */

#define TW 1616u
#define TH 968u
#define TOWN_VIEW_X (-672)
#define TOWN_VIEW_Y (-64)

/* Cross-lane enforced pins (sibling lanes; facts, not claims). */
#define PIN_TOWN_INDEX 0xa700482du /* map-compose/town-palette/pl2/text/ui */
#define PIN_TOWN_RGB   0xdb0743e9u /* plain apply == pl2 L31 identity      */
#define PIN_SHADE_L12  0x0f2b379au /* PL2_SHADE_BLIT L12 shaded plain town */
#define PIN_MP_LA      0x620c57d4u /* sprite-over-map decode pins          */
#define PIN_MP_RA      0x751e805du
#define PIN_MP_TR      0xe5d297ffu
#define PIN_UNIT       0x0ffbc399u /* 151x227 unit canvas, 4672 opaque     */
#define PIN_MENU_DEC   0x82c5ff85u /* menupanel f0 decode (ui lane)        */
#define PIN_CTRL_DEC   0xb369fdbcu /* ctrlpnl7 f0 decode (ui lane)         */
#define PIN_TBL_COUNT  5391u
#define PIN_FONT16_FRAMES "6bf39c0a0a9010ff" /* FONT_REAL_PAIR FNV-1a-64  */

/* text-over-map sibling placement pins: font16 x 4 strings over the
 * PLAIN town — the text-stack interlock (k_place_pins[0] row). */
static const uint32_t k_sibling_pins[4] = {
    0x103aa0d3u, 0x791b2e0du, 0xb201a190u, 0x932b3d35u
};
/* font_real_render deterministic selection (records, lengths 1..4). */
static const uint32_t k_sel_record[4] = { 3404, 3345, 777, 713 };

/* This lane's stage pins (discovered run-001 gcc, enforced on every
 * later run; gcc == clang, rerun-stable). */
#define PIN_PC_S2      0x512ae3c8u /* shaded town + unit                  */
#define PIN_PC_S3      0x4e298781u /* + 4 real strings                    */
#define PIN_PC_S4      0xbb7d78d1u /* + occlusion string                  */
#define PIN_PC_S5      0x1833b91bu /* + panels: THE postcard index        */
#define PIN_PC_RGB     0xf9b5bd55u /* postcard RGB (ACT1 pal.dat)         */
#define PIN_PC_PPM     0x9ef40a1au /* postcard PPM file                   */
#define PIN_PC_L31_S5  0xa090e16eu /* identity-LUT postcard (== no-shade) */
#define PIN_PC_L31_RGB 0xbcf8c4cdu

#define REAL_LEVEL 12 /* chosen light level (pl2 lane pinned L12 town) */

/* The four sibling text pens (text-over-map placements). */
static const int32_t k_pens[4][2] = {
    { 96, 128 }, { 704, 464 }, { 1184, 768 }, { 160, 832 }
};

/* LANE POLICY placements (documented; deterministic constants). */
#define UNIT_ANCHOR_X 800 /* iso cell (20,28) -> (128,384) map px       */
#define UNIT_ANCHOR_Y 448
#define UNIT_W 151u
#define UNIT_H 227u
#define UNIT_DX 715
#define UNIT_DY 277
#define MENU_X 748 /* ui-panel-compose placements                      */
#define MENU_Y 436
#define CTRL_X 40
#define CTRL_Y 824
/* Occlusion placement: the length-4 real string at (760,430) — its
 * four glyph frames fall inside the menupanel's fully-opaque rect
 * except their top rows (rows [430,436) stay visible), so the panel
 * demonstrably covers world-space text (the modal-ESC-menu policy);
 * the L1 record is '_' with only 8 ink px — too sparse to probe.    */
#define OCC_X 760
#define OCC_Y 430

#define SCRATCH_CAP 8192u
#define HDC_BASE 0x00020000u
#define ARENA 0x00100000u
#define A_STR 0x00010000u
#define A_RECT 0x00010100u

typedef struct {
    d2r_font_tbl font;
    d2r_dc6 sheet;
    uint8_t *tbuf, *dbuf;
} real_font;

/* Decode one real MP layer frame (8 dirs x 13 frames; dir0/frame0). */
static void real_decode(const char *path, uint32_t exp_w, uint32_t exp_h,
                        int32_t exp_ox, int32_t exp_oy, d2r_dc6 *dc_out,
                        uint8_t **bytes_out, size_t *len_out,
                        uint8_t **canvas, size_t *cbytes) {
    *bytes_out = NULL;
    *len_out = 0;
    int rc = d2r_dc6_from_file(dc_out, path, bytes_out, len_out);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", path,
               d2r_dc6_errstr(rc));
        printf("town_postcard smoke: SKIP (no real evidence this run)\n");
        exit(0);
    }
    CHECK(dc_out->directions == 8 && dc_out->frames_per_direction == 13);
    CHECK(dc_out->frames[0].width == exp_w &&
          dc_out->frames[0].height == exp_h);
    CHECK(dc_out->frames[0].offset_x == exp_ox &&
          dc_out->frames[0].offset_y == exp_oy);
    *cbytes = (size_t)exp_w * exp_h;
    *canvas = (uint8_t *)xcalloc(*cbytes, 1);
    CHECK(d2r_dc6_decode_frame(dc_out, 0, *canvas, *cbytes) ==
          (long)*cbytes);
}

/* One placement through the production font_raster path; returns the
 * resulting whole-surface FNV. */
static uint32_t place_font_raster(uint8_t *stage, const d2r_font_tbl *font,
                                  const d2r_dc6 *sheet,
                                  const uint16_t *codes, uint32_t n,
                                  int32_t x, int32_t y, uint8_t *scratch) {
    d2r_surface s;
    s.w = TW; s.h = TH; s.pitch = TW; s.indices = stage;
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
    d2r_font_raster_metrics mm;
    CHECK(d2r_font_raster_text(&s, (size_t)TW * TH, font, sheet, codes, n,
                               x, y, &ro, &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.cells == (long)n && mm.misses == 0);
    return fnv1a(stage, (size_t)TW * TH);
}

/* The guest DrawTextA body over the same baseline must be
 * FNV-identical to the font_raster render (text-over-map contract,
 * re-proven on this lane's baselines). */
static void check_drawtext(d2r_memory *mem, uint32_t hdc,
                           const uint8_t *pre, const real_font *rf,
                           const uint16_t *codes, uint32_t n, int32_t x,
                           int32_t y, uint8_t *dtc, uint8_t *scratch,
                           uint32_t want_fnv) {
    memcpy(dtc, pre, (size_t)TW * TH);
    d2r_surface s;
    s.w = TW; s.h = TH; s.pitch = TW; s.indices = dtc;
    d2r_user32_text_ctx ctx;
    d2r_user32_text_ctx_init(&ctx, &rf->font, &rf->sheet, &s,
                             (size_t)TW * TH, scratch, SCRATCH_CAP);
    CHECK(d2r_user32_text_attach(hdc, &ctx) == D2R_USER32_TEXT_OK);
    uint32_t a = A_STR;
    for (uint32_t j = 0; j < n; j++)
        d2r_store8(mem, a++, (uint8_t)codes[j], 0);
    d2r_store8(mem, a, 0, 0);
    d2r_store32(mem, A_RECT, (uint32_t)x, 0);
    d2r_store32(mem, A_RECT + 4u, (uint32_t)y, 0);
    d2r_store32(mem, A_RECT + 8u, TW, 0);
    d2r_store32(mem, A_RECT + 12u, TH, 0);
    int drc = d2r_user32_text_draw_text_a(mem, hdc, A_STR, -1, A_RECT,
                                          D2R_DT_TOP | D2R_DT_LEFT);
    CHECK(drc == (int)rf->font.height);
    CHECK(fnv1a(dtc, (size_t)TW * TH) == want_fnv);
    (void)d2r_user32_text_detach(hdc);
}

/* The full 5-stage pipeline (production path). All six stage buffers
 * are caller-allocated; stage FNVs are taken by the caller. */
static void real_run(const d2r_ds1 *map, const d2r_dt1 *const *sets,
                     uint32_t nsets, const d2r_pl2 *pl2, int level,
                     int skip_shade, const d2r_surface *unit,
                     const real_font *rf, const uint16_t (*codes)[4],
                     const uint32_t *vlens, const uint16_t *occ_codes,
                     uint32_t occ_n, const d2r_surface *menu,
                     const d2r_surface *ctrl, uint8_t **st, uint32_t *rgb,
                     const d2r_palette *pal, uint8_t *scratch) {
    const size_t npix = (size_t)TW * TH;
    d2r_surface s;
    s.w = TW; s.h = TH; s.pitch = TW;

    /* stage 0: the map                                               */
    s.indices = st[0];
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = TOWN_VIEW_X;
    o.view_y = TOWN_VIEW_Y;
    d2r_map_compose_stats stats;
    long npx = d2r_map_compose_multi(map, sets, nsets, &s, npix, &o,
                                     &stats);
    CHECK(npx == 1342110);
    CHECK(stats.tiles_drawn == 132 && stats.misses == 9187 &&
          stats.hidden_skipped == 29);

    /* stage 1: world light                                           */
    if (skip_shade) {
        memcpy(st[1], st[0], npix);
    } else {
        const uint8_t *lut = d2r_pl2_lut(pl2, D2R_PL2_LIGHT_LEVEL, level);
        CHECK(lut != NULL);
        CHECK(shade_blit_normal(st[1], st[0], npix, lut) == (long)npix);
    }

    /* stage 2: the unit                                              */
    memcpy(st[2], st[1], npix);
    s.indices = st[2];
    CHECK(d2r_raster_blit(&s, npix, UNIT_DX, UNIT_DY, unit,
                          (size_t)UNIT_W * UNIT_H,
                          &(d2r_raster_rect){ 0, 0, UNIT_W, UNIT_H },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);

    /* stages 3/4: the four real strings, then the occlusion string   */
    memcpy(st[3], st[2], npix);
    for (uint32_t L = 0; L < 4u; L++)
        place_font_raster(st[3], &rf->font, &rf->sheet, codes[L], vlens[L],
                          k_pens[L][0], k_pens[L][1], scratch);
    memcpy(st[4], st[3], npix);
    place_font_raster(st[4], &rf->font, &rf->sheet, occ_codes, occ_n, OCC_X,
                      OCC_Y, scratch);

    /* stage 5: the panels (UI topmost)                               */
    memcpy(st[5], st[4], npix);
    s.indices = st[5];
    CHECK(d2r_raster_blit(&s, npix, MENU_X, MENU_Y, menu,
                          (size_t)menu->w * menu->h,
                          &(d2r_raster_rect){ 0, 0, menu->w, menu->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    CHECK(d2r_raster_blit(&s, npix, CTRL_X, CTRL_Y, ctrl,
                          (size_t)ctrl->w * ctrl->h,
                          &(d2r_raster_rect){ 0, 0, ctrl->w, ctrl->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);

    d2r_palette_apply(pal, st[5], rgb, npix);
}

/* Decode a 1-direction UI panel DC6 (structural facts + decode pin). */
static void decode_panel(const char *path, uint32_t exp_w, uint32_t exp_h,
                         uint32_t exp_dirs_times_fpd, uint32_t exp_zeros,
                         uint32_t pin, d2r_dc6 *dc, uint8_t **canvas) {
    uint8_t *bytes = NULL;
    size_t len = 0;
    int rc = d2r_dc6_from_file(dc, path, &bytes, &len);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", path,
               d2r_dc6_errstr(rc));
        printf("town_postcard smoke: SKIP (no real evidence this run)\n");
        exit(0);
    }
    CHECK(dc->directions * dc->frames_per_direction == exp_dirs_times_fpd);
    CHECK(dc->frames[0].width == exp_w && dc->frames[0].height == exp_h);
    size_t cb = (size_t)exp_w * exp_h;
    *canvas = (uint8_t *)xcalloc(cb, 1);
    CHECK(d2r_dc6_decode_frame(dc, 0, *canvas, cb) == (long)cb);
    uint32_t zeros = 0;
    for (size_t i = 0; i < cb; i++)
        if (!(*canvas)[i]) zeros++;
    CHECK(zeros == exp_zeros);
    CHECK(fnv1a(*canvas, cb) == pin);
    printf("smoke panel %s f0: %ux%u transparent %u/%zu, fnv1a=%08x "
           "(pin OK)\n", path, exp_w, exp_h, zeros, cb,
           fnv1a(*canvas, cb));
    free(bytes);
}

static int smoke_real(int argc, char **argv) {
    if (argc < 17) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <DS1> <pal.dat> <PL2> <floor.dt1> "
                "<fence.dt1> <objects.dt1> <trees.dt1> <LA.dc6> <RA.dc6> "
                "<TR.dc6> <menupanel.DC6> <ctrlpnl7.DC6> <string.tbl> "
                "<font-root>\n", argv[0]);
        return 2;
    }
    const char *outdir = argv[2];
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "smoke: mkdir %s: %s\n", outdir, strerror(errno));
        return 2;
    }

    /* ---- the real composed town (cross-lane pinned) ---- */
    uint8_t *ds1_bytes = NULL;
    size_t ds1_len = 0;
    d2r_ds1 map;
    int rc = d2r_ds1_from_file(&map, argv[3], &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[3],
               d2r_ds1_errstr(rc));
        printf("town_postcard smoke: SKIP (no real evidence this run)\n");
        return 0;
    }
    printf("smoke ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n", argv[3],
           ds1_len, map.version, map.width, map.height, map.wall_count,
           map.floor_count);
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    const uint32_t nsets = 4;
    d2r_dt1 parsed[4];
    const d2r_dt1 *sets[4];
    uint8_t *set_bytes[4];
    size_t set_lens[4];
    uint32_t total_tiles = 0;
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        rc = d2r_dt1_from_file(&parsed[s], argv[6 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            printf("smoke: %s: %s — staging absent, SKIP\n", argv[6 + s],
                   d2r_dt1_errstr(rc));
            printf("town_postcard smoke: SKIP (no real evidence this "
                   "run)\n");
            d2r_ds1_free(&map);
            free(ds1_bytes);
            return 0;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
        printf("  dt1 %s: %zu B, %u tiles\n", argv[6 + s], set_lens[s],
               parsed[s].tile_count);
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md    */

    const size_t npix = (size_t)TW * TH;

    /* palettes: ACT1 pal.dat (display LUT) + Pal.PL2 (light tables)  */
    d2r_palette pal;
    rc = d2r_pal_from_dat_file(&pal, argv[4]);
    if (rc != D2R_PAL_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[4],
               d2r_pal_errstr(rc));
        printf("town_postcard smoke: SKIP (no real evidence this run)\n");
        d2r_ds1_free(&map);
        free(ds1_bytes);
        return 0;
    }
    d2r_pl2 pl2;
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    rc = d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len);
    if (rc != D2R_PAL_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[5],
               d2r_pal_errstr(rc));
        printf("town_postcard smoke: SKIP (no real evidence this run)\n");
        d2r_ds1_free(&map);
        free(ds1_bytes);
        return 0;
    }
    CHECK(pl2_len == D2R_PL2_SIZE);

    /* pipeline buffers (main run + rerun + L31 + no-shade variants)  */
    uint8_t *st[6], *st2[6], *st31[6], *stns[6];
    for (int i = 0; i < 6; i++) {
        st[i] = (uint8_t *)xcalloc(npix, 1);
        st2[i] = (uint8_t *)xcalloc(npix, 1);
        st31[i] = (uint8_t *)xcalloc(npix, 1);
        stns[i] = (uint8_t *)xcalloc(npix, 1);
    }
    uint32_t *rgb = (uint32_t *)xcalloc(npix, sizeof *rgb);
    uint32_t *rgb2 = (uint32_t *)xcalloc(npix, sizeof *rgb2);
    uint32_t *rgb31 = (uint32_t *)xcalloc(npix, sizeof *rgb31);
    uint32_t *rgbns = (uint32_t *)xcalloc(npix, sizeof *rgbns);
    uint8_t *scratch = (uint8_t *)xcalloc(SCRATCH_CAP, 1);
    uint8_t *dtc = (uint8_t *)xcalloc(npix, 1);
    uint8_t *got = (uint8_t *)xcalloc(npix, 1);

    /* the unit: decode + stack TR,LA,RA (sprite-over-map contract)   */
    d2r_dc6 la_dc, ra_dc, tr_dc;
    uint8_t *la_b, *ra_b, *tr_b, *la_c, *ra_c, *tr_c;
    size_t la_l, ra_l, tr_l, la_cb, ra_cb, tr_cb;
    real_decode(argv[10], 54, 120, 12, -18, &la_dc, &la_b, &la_l, &la_c,
                &la_cb);
    real_decode(argv[11], 75, 99, -85, -56, &ra_dc, &ra_b, &ra_l, &ra_c,
                &ra_cb);
    real_decode(argv[12], 49, 168, -17, 3, &tr_dc, &tr_b, &tr_l, &tr_c,
                &tr_cb);
    CHECK(fnv1a(la_c, la_cb) == PIN_MP_LA);
    CHECK(fnv1a(ra_c, ra_cb) == PIN_MP_RA);
    CHECK(fnv1a(tr_c, tr_cb) == PIN_MP_TR);
    printf("smoke sprite decodes: LA %08x RA %08x TR %08x (pins OK)\n",
           fnv1a(la_c, la_cb), fnv1a(ra_c, ra_cb), fnv1a(tr_c, tr_cb));

    uint8_t *unit_buf = (uint8_t *)xcalloc(UNIT_W * UNIT_H, 1);
    d2r_surface unit;
    unit.w = UNIT_W; unit.h = UNIT_H; unit.pitch = UNIT_W;
    unit.indices = unit_buf;
    long opaque = 0;
    {
        /* unit-canvas stacking (sprite-over-map contract): union
         * origin at (-85,-171) relative to the anchor; layer (ox,oy)
         * -> canvas left = ox+85, top = -oy-h+171; draw order
         * TR, LA, RA (documented). The canvas then lands on the
         * shaded map at (UNIT_DX, UNIT_DY) = the anchor's union
         * origin (iso cell (20,28) -> map px (128,384) -> (800,448)).
         * The hand recomposition below stacks the SAME layers
         * directly at absolute positions — equality of the two
         * application styles is part of what the memcmp proves.    */
        const struct { const uint8_t *px; uint32_t w, h; int32_t dx, dy; }
            layers[3] = {
                { tr_c, 49, 168, -17 + 85, -3 - 168 + 171 },
                { la_c, 54, 120, 12 + 85, -18 - 120 + 171 },
                { ra_c, 75, 99, -85 + 85, 56 - 99 + 171 },
            };
        for (size_t i = 0; i < 3; i++) {
            d2r_surface lay;
            lay.w = layers[i].w; lay.h = layers[i].h;
            lay.pitch = layers[i].w;
            /* cast away const: raster_blit borrows and never writes   */
            lay.indices = (uint8_t *)(uintptr_t)layers[i].px;
            CHECK(d2r_raster_blit(
                      &unit, (size_t)UNIT_W * UNIT_H, layers[i].dx,
                      layers[i].dy, &lay,
                      (size_t)layers[i].w * layers[i].h,
                      &(d2r_raster_rect){ 0, 0, layers[i].w, layers[i].h },
                      &(d2r_raster_blit_options){ 0, 1, 0 }) ==
                  D2R_RASTER_OK);
        }
        for (size_t i = 0; i < UNIT_W * UNIT_H; i++)
            if (unit_buf[i]) opaque++;
    }
    CHECK(fnv1a(unit_buf, UNIT_W * UNIT_H) == PIN_UNIT);
    CHECK(opaque == 4672);
    printf("smoke unit canvas: %ux%u, %ld opaque px, fnv1a=%08x (pin "
           "OK)\n", UNIT_W, UNIT_H, opaque,
           fnv1a(unit_buf, UNIT_W * UNIT_H));

    /* the panels: decode + structural facts (ui-panel-compose pins)  */
    d2r_dc6 menu_dc, ctrl_dc;
    uint8_t *menu_c = NULL, *ctrl_c = NULL;
    decode_panel(argv[13], 120, 96, 1, 0, PIN_MENU_DEC, &menu_dc, &menu_c);
    decode_panel(argv[14], 117, 104, 6, 5031, PIN_CTRL_DEC, &ctrl_dc,
                 &ctrl_c);
    d2r_surface menu_s, ctrl_s;
    menu_s.w = 120; menu_s.h = 96; menu_s.pitch = 120;
    menu_s.indices = menu_c;
    ctrl_s.w = 117; ctrl_s.h = 104; ctrl_s.pitch = 117;
    ctrl_s.indices = ctrl_c;

    /* the text stack: real string.tbl + font16 (font-real-render
     * selection, pinned to the sibling lanes)                        */
    size_t tbl_len = 0;
    uint8_t *tbl_bytes = slurp(argv[15], &tbl_len);
    if (tbl_bytes == NULL) {
        printf("smoke: %s: read failed — SKIP\n", argv[15]);
        printf("town_postcard smoke: SKIP (no real evidence this run)\n");
        return 0;
    }
    d2r_tbl tbl;
    CHECK(d2r_tbl_open(&tbl, tbl_bytes, tbl_len) == D2R_TBL_OK);
    CHECK(d2r_tbl_count(&tbl) == PIN_TBL_COUNT);
    char vals[4][64];
    uint32_t vlens[4];
    int have[4] = { 0, 0, 0, 0 };
    for (uint32_t i = 0; i < d2r_tbl_count(&tbl); i++) {
        uint32_t record = 0, vlen = 0;
        const char *key = NULL, *value = NULL;
        if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) != D2R_TBL_OK)
            continue;
        (void)key;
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
    for (uint32_t L = 0; L < 4u; L++) {
        uint32_t found = 0;
        for (uint32_t i = 0; i < d2r_tbl_count(&tbl) && !found; i++) {
            uint32_t record = 0, vlen = 0;
            const char *key = NULL, *value = NULL;
            if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) !=
                D2R_TBL_OK)
                continue;
            (void)key;
            if (vlen != L + 1u) continue;
            uint32_t j;
            for (j = 0; j < vlen; j++)
                if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E)
                    break;
            if (j < vlen) continue;
            found = record;
        }
        CHECK(found == k_sel_record[L]);
        CHECK(have[L]);
        printf("real sel L=%u record=%u vlen=%u (pin OK)\n", L + 1u, found,
               vlens[L]);
    }

    real_font rf;
    char path[512];
    size_t tlen = 0, dlen = 0;
    CHECK(snprintf(path, sizeof path, "%s/font16.tbl", argv[16]) <
          (int)sizeof path);
    rf.tbuf = slurp(path, &tlen);
    CHECK(snprintf(path, sizeof path, "%s/font16.DC6", argv[16]) <
          (int)sizeof path);
    rf.dbuf = slurp(path, &dlen);
    CHECK(rf.tbuf != NULL && rf.dbuf != NULL);
    CHECK(d2r_font_tbl_open(&rf.font, rf.tbuf, tlen) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&rf.sheet, rf.dbuf, dlen) == D2R_DC6_OK);
    CHECK(rf.font.glyph_count == 256 && rf.font.height == 10);
    CHECK(rf.sheet.frame_count == 256);
    for (uint32_t i = 0; i < 256u; i++)
        CHECK(rf.sheet.frames[i].width == 14 &&
              rf.sheet.frames[i].height == 16);
    {
        uint64_t fh = 0xcbf29ce484222325ull;
        uint8_t *canvas = (uint8_t *)xcalloc(14u * 16u, 1);
        for (uint32_t i = 0; i < 256u; i++) {
            CHECK(d2r_dc6_decode_frame(&rf.sheet, i, canvas, 14u * 16u) ==
                  14l * 16l);
            fh = fnv1a64(canvas, 14u * 16u, fh);
        }
        free(canvas);
        char pin[17];
        CHECK(snprintf(pin, sizeof pin, "%016llx",
                       (unsigned long long)fh) == 16);
        CHECK(strcmp(pin, PIN_FONT16_FRAMES) == 0);
        printf("real font16: hdrH=10 cell=14x16 frames_fnv=%s (pin OK)\n",
               pin);
    }

    uint16_t codes[4][4];
    for (uint32_t L = 0; L < 4u; L++)
        for (uint32_t j = 0; j < vlens[L]; j++)
            codes[L][j] = (uint16_t)(uint8_t)vals[L][j];

    d2r_memory *mem = d2r_mem_create(ARENA);
    CHECK(mem != NULL);

    /* ---- RUN #1: the postcard at L12 (fills st[] + rgb) ---- */
    real_run(&map, sets, nsets, &pl2, REAL_LEVEL, 0, &unit, &rf, codes,
             vlens, codes[3], vlens[3], &menu_s, &ctrl_s, st, rgb,
             &pal, scratch);

    /* cross-lane stage pins                                          */
    CHECK(fnv1a(st[0], npix) == PIN_TOWN_INDEX);
    {
        d2r_palette_apply(&pal, st[0], rgb2, npix);
        uint32_t tf = fnv1a((uint8_t *)rgb2, npix * sizeof *rgb2);
        CHECK(tf == PIN_TOWN_RGB);
        printf("smoke town rgb fnv1a=%08x (pin db0743e9, cross-lane)\n",
               tf);
    }
    {
        const uint8_t *lut12 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL,
                                           REAL_LEVEL);
        CHECK(lut12 != NULL);
        CHECK(memcmp(lut12, pl2_bytes + 0x400u + REAL_LEVEL * 256u, 256) ==
              0); /* API LUT == raw file bytes at 0x400 + 12*256        */
        uint8_t ident = 1;
        for (uint32_t i = 0; i < 256; i++)
            if (lut12[i] != (uint8_t)i) ident = 0;
        CHECK(ident == 0); /* L12 must NOT be the identity              */
        uint32_t s1fnv = fnv1a(st[1], npix);
        CHECK(s1fnv == PIN_SHADE_L12);
        printf("smoke shade L12 index fnv1a=%08x (pin 0f2b379a, "
               "cross-lane)\n", s1fnv);
    }
    {
        const uint8_t *lut31 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 31);
        CHECK(lut31 != NULL);
        for (uint32_t i = 0; i < 256; i++)
            CHECK(lut31[i] == (uint8_t)i); /* the identity-LUT fact    */
    }

    /* this lane's stage chain                                        */
    uint32_t s2fnv = fnv1a(st[2], npix);
    uint32_t s3fnv = fnv1a(st[3], npix);
    uint32_t s4fnv = fnv1a(st[4], npix);
    uint32_t s5fnv = fnv1a(st[5], npix);
    uint32_t rgbfnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
    check_pin(s2fnv, PIN_PC_S2, "postcard S2 (shade+unit)");
    check_pin(s3fnv, PIN_PC_S3, "postcard S3 (+4 strings)");
    check_pin(s4fnv, PIN_PC_S4, "postcard S4 (+occlusion)");
    check_pin(s5fnv, PIN_PC_S5, "postcard S5 (+panels)");
    check_pin(rgbfnv, PIN_PC_RGB, "postcard rgb");
    printf("smoke stages: s2=%08x s3=%08x s4=%08x s5=%08x rgb=%08x\n",
           s2fnv, s3fnv, s4fnv, s5fnv, rgbfnv);

    /* ---- TEXT-STACK INTERLOCK: the four sibling placements over
     * ---- the PLAIN town must equal text-over-map's font16 pins. -- */
    for (uint32_t L = 0; L < 4u; L++) {
        memcpy(got, st[0], npix);
        uint32_t f = place_font_raster(got, &rf.font, &rf.sheet, codes[L],
                                       vlens[L], k_pens[L][0], k_pens[L][1],
                                       scratch);
        CHECK(f == k_sibling_pins[L]);
        printf("real interlock L=%u pen=(%d,%d) fnv=%08x (== text-over-map "
               "pin)\n", L + 1u, k_pens[L][0], k_pens[L][1], f);
    }

    /* DrawTextA body == font_raster on THIS lane's baselines         */
    for (uint32_t L = 0; L < 4u; L++) {
        memcpy(got, st[2], npix);
        uint32_t want = place_font_raster(got, &rf.font, &rf.sheet,
                                          codes[L], vlens[L], k_pens[L][0],
                                          k_pens[L][1], scratch);
        check_drawtext(mem, HDC_BASE + 4u * L, st[2], &rf, codes[L],
                       vlens[L], k_pens[L][0], k_pens[L][1], dtc, scratch,
                       want);
        printf("real drawtext L=%u rc=%d fnv=%08x (== font_raster)\n",
               L + 1u, (int)rf.font.height, want);
    }
    {
        memcpy(got, st[3], npix);
        uint32_t want = place_font_raster(got, &rf.font, &rf.sheet,
                                          codes[3], vlens[3], OCC_X, OCC_Y,
                                          scratch);
        check_drawtext(mem, HDC_BASE + 16u, st[3], &rf, codes[3],
                       vlens[3],
                       OCC_X, OCC_Y, dtc, scratch, want);
        printf("real drawtext occlusion pen=(%d,%d) fnv=%08x (== "
               "font_raster)\n", OCC_X, OCC_Y, want);
    }

    /* ---- hand recomposition in the documented order ---- */
    /* every sprite/text/panel layer is RE-DECODED here (parse #2).   */
    uint8_t *hand = (uint8_t *)xcalloc(npix, 1);
    int8_t *writer = (int8_t *)xcalloc(npix, 1);
    uint8_t *wpx = (uint8_t *)xcalloc(npix, 1);
    {
        d2r_dc6 la2, ra2, tr2, menu2, ctrl2;
        uint8_t *lb, *rb, *tb, *mb, *cb;
        size_t ll, rl, tl, ml, cl;
        CHECK(d2r_dc6_from_file(&la2, argv[10], &lb, &ll) == D2R_DC6_OK);
        CHECK(d2r_dc6_from_file(&ra2, argv[11], &rb, &rl) == D2R_DC6_OK);
        CHECK(d2r_dc6_from_file(&tr2, argv[12], &tb, &tl) == D2R_DC6_OK);
        CHECK(d2r_dc6_from_file(&menu2, argv[13], &mb, &ml) == D2R_DC6_OK);
        CHECK(d2r_dc6_from_file(&ctrl2, argv[14], &cb, &cl) == D2R_DC6_OK);
        uint8_t *la2c = (uint8_t *)xcalloc(54u * 120u, 1);
        uint8_t *ra2c = (uint8_t *)xcalloc(75u * 99u, 1);
        uint8_t *tr2c = (uint8_t *)xcalloc(49u * 168u, 1);
        uint8_t *menu2c = (uint8_t *)xcalloc(120u * 96u, 1);
        uint8_t *ctrl2c = (uint8_t *)xcalloc(117u * 104u, 1);
        CHECK(d2r_dc6_decode_frame(&la2, 0, la2c, 54u * 120u) ==
              54l * 120l);
        CHECK(d2r_dc6_decode_frame(&ra2, 0, ra2c, 75u * 99u) == 75l * 99l);
        CHECK(d2r_dc6_decode_frame(&tr2, 0, tr2c, 49u * 168u) ==
              49l * 168l);
        CHECK(d2r_dc6_decode_frame(&menu2, 0, menu2c, 120u * 96u) ==
              120l * 96l);
        CHECK(d2r_dc6_decode_frame(&ctrl2, 0, ctrl2c, 117u * 104u) ==
              117l * 104l);

        hand_layer sprites[3] = {
            /* absolute positions == canvas-relative stacking + the
             * (UNIT_DX, UNIT_DY) placement: top = UNIT_DY + dy_rel   */
            { tr2c, 49, 168, UNIT_ANCHOR_X - 17, UNIT_DY + (-3 - 168 + 171) },
            { la2c, 54, 120, UNIT_ANCHOR_X + 12, UNIT_DY + (-18 - 120 + 171) },
            { ra2c, 75, 99, UNIT_ANCHOR_X - 85, UNIT_DY + (56 - 99 + 171) },
        };
        hand_text texts[5] = {
            { codes[0], vlens[0], k_pens[0][0], k_pens[0][1] },
            { codes[1], vlens[1], k_pens[1][0], k_pens[1][1] },
            { codes[2], vlens[2], k_pens[2][0], k_pens[2][1] },
            { codes[3], vlens[3], k_pens[3][0], k_pens[3][1] },
            { codes[3], vlens[3], OCC_X, OCC_Y },
        };
        hand_layer panels[2] = {
            { menu2c, 120, 96, MENU_X, MENU_Y },
            { ctrl2c, 117, 104, CTRL_X, CTRL_Y },
        };
        const uint8_t *lut12 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL,
                                           REAL_LEVEL);

        /* the documented order (the frame under test)                */
        hand_compose(hand, writer, wpx, TW, TH, st[0], lut12, 0, 0,
                     sprites, 3, texts, 5, panels, 2, &rf.font, &rf.sheet,
                     scratch, SCRATCH_CAP);
        long dd = diff_count(hand, st[5], npix);
        CHECK(dd == 0);
        printf("smoke hand recompose: whole 1616x968 memcmp == 0 "
               "(map->shade->sprite->text->panels)\n");

        /* flips must NOT reproduce the frame                         */
        uint8_t *flip = (uint8_t *)xcalloc(npix, 1);
        hand_compose(flip, NULL, NULL, TW, TH, st[0], lut12, 0, 1,
                     sprites, 3, texts, 5, panels, 2, &rf.font, &rf.sheet,
                     scratch, SCRATCH_CAP);
        long d_tp = diff_count(flip, st[5], npix);
        CHECK(d_tp > 0);
        hand_compose(flip, NULL, NULL, TW, TH, st[0], lut12, 1, 0,
                     sprites, 3, texts, 5, panels, 2, &rf.font, &rf.sheet,
                     scratch, SCRATCH_CAP);
        long d_ss = diff_count(flip, st[5], npix);
        CHECK(d_ss > 0);
        printf("smoke order flips: text/panels %ld px, shade/sprite %ld px "
               "differ (documented order is load-bearing)\n", d_tp, d_ss);
        free(flip);

        free(ctrl2c);
        free(menu2c);
        free(tr2c);
        free(ra2c);
        free(la2c);
        d2r_dc6_free(&ctrl2);
        d2r_dc6_free(&menu2);
        d2r_dc6_free(&tr2);
        d2r_dc6_free(&ra2);
        d2r_dc6_free(&la2);
        free(cb);
        free(mb);
        free(tb);
        free(rb);
        free(lb);
    }

    /* ---- final PPM + probe read-back ---- */
    uint8_t *rgb3 = rgb32_to_rgb3(rgb, npix);
    CHECK(snprintf(path, sizeof path, "%s/town_postcard_L%d.ppm", outdir,
                   REAL_LEVEL) < (int)sizeof path);
    uint32_t ppm_fnv = 0;
    CHECK(write_ppm(path, rgb3, TW, TH, &ppm_fnv) == 0);
    check_pin(ppm_fnv, PIN_PC_PPM, "postcard ppm file");
    uint32_t rw = 0, rh = 0;
    uint8_t *back = read_ppm_rgb3(path, &rw, &rh);
    CHECK(back != NULL && rw == TW && rh == TH);
    CHECK(memcmp(back, rgb3, npix * 3u) == 0);
    printf("smoke ppm %s: file fnv1a=%08x (read-back %ux%u exact)\n", path,
           ppm_fnv, rw, rh);

    /* per-layer probes from the PPM on disk                          */
    {
        uint8_t *ink = (uint8_t *)xcalloc(npix, 1);
        uint8_t *twp2 = (uint8_t *)xcalloc(npix, 1);
        hand_text texts[5] = {
            { codes[0], vlens[0], k_pens[0][0], k_pens[0][1] },
            { codes[1], vlens[1], k_pens[1][0], k_pens[1][1] },
            { codes[2], vlens[2], k_pens[2][0], k_pens[2][1] },
            { codes[3], vlens[3], k_pens[3][0], k_pens[3][1] },
            { codes[3], vlens[3], OCC_X, OCC_Y },
        };
        text_walk(ink, twp2, TW, TH, texts, 5, &rf.font, &rf.sheet,
                  scratch, SCRATCH_CAP);
        hand_layer unit_layer = {
            unit_buf, UNIT_W, UNIT_H, UNIT_DX, UNIT_DY
        };
        hand_layer panels[2] = {
            { menu_c, 120, 96, MENU_X, MENU_Y },
            { ctrl_c, 117, 104, CTRL_X, CTRL_Y },
        };
        const uint8_t *lut12 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL,
                                           REAL_LEVEL);
        probe_set ps;
        probe_set_init(&ps);
        build_probes(&ps, TW, TH, st[0], lut12, &pal, &unit_layer, ink,
                     twp2, panels, 2);
        uint32_t total = 0;
        total += check_probe_class(&ps, PR_MAP, 16, back, TW,
                                   "map(shaded)");
        total += check_probe_class(&ps, PR_SPRITE, 16, back, TW, "sprite");
        total += check_probe_class(&ps, PR_TEXT, 16, back, TW, "text");
        total += check_probe_class(&ps, PR_PANEL, 16, back, TW, "panel");
        total += check_probe_class(&ps, PR_SPR_HOLE, 16, back, TW,
                                   "sprite-hole");
        total += check_probe_class(&ps, PR_TEXT_HOLE, 16, back, TW,
                                   "text-hole");
        total += check_probe_class(&ps, PR_PANEL_HOLE, 16, back, TW,
                                   "panel-hole");
        total += check_probe_class(&ps, PR_TEXT_COVERED, 16, back, TW,
                                   "txt-under-panel");
        printf("smoke probes: %u px total, all 8 classes >= 16 (mission "
               "bar)\n", total);
        free(ink);
        free(twp2);
    }

    /* ---- identity-LUT trick: L31 == no shade at all ---- */
    real_run(&map, sets, nsets, &pl2, 31, 0, &unit, &rf, codes, vlens,
             codes[3], vlens[3], &menu_s, &ctrl_s, st31, rgb31, &pal,
             scratch);
    CHECK(memcmp(st31[1], st[0], npix) == 0); /* L31 shade == plain    */
    CHECK(fnv1a(st31[1], npix) == PIN_TOWN_INDEX);
    real_run(&map, sets, nsets, &pl2, 0, 1, &unit, &rf, codes, vlens,
             codes[3], vlens[3], &menu_s, &ctrl_s, stns, rgbns, &pal,
             scratch);
    CHECK(memcmp(stns[5], st31[5], npix) == 0); /* skip == identity    */
    CHECK(memcmp(rgbns, rgb31, npix * sizeof *rgb) == 0);
    CHECK(diff_count(st31[5], st[5], npix) > 0); /* L12 is load-bearing */
    {
        uint32_t l31 = fnv1a(st31[5], npix);
        uint32_t l31rgb = fnv1a((uint8_t *)rgb31, npix * sizeof *rgb31);
        check_pin(l31, PIN_PC_L31_S5, "postcard L31 index (== no-shade)");
        check_pin(l31rgb, PIN_PC_L31_RGB, "postcard L31 rgb");
        CHECK(snprintf(path, sizeof path, "%s/town_postcard_L31.ppm",
                       outdir) < (int)sizeof path);
        uint8_t *rgb3_31 = rgb32_to_rgb3(rgb31, npix);
        uint32_t pf = 0;
        CHECK(write_ppm(path, rgb3_31, TW, TH, &pf) == 0);
        free(rgb3_31);
        printf("smoke L31 trick: shade(L31)==plain town (a700482d), "
               "pipeline(L31) == no-shade byte-for-byte, index=%08x "
               "rgb=%08x\n", l31, l31rgb);
    }

    /* ---- RUN #2: byte-identical rerun ---- */
    real_run(&map, sets, nsets, &pl2, REAL_LEVEL, 0, &unit, &rf, codes,
             vlens, codes[3], vlens[3], &menu_s, &ctrl_s, st2, rgb2,
             &pal, scratch);
    for (int i = 0; i < 6; i++)
        CHECK(memcmp(st2[i], st[i], npix) == 0);
    CHECK(memcmp(rgb2, rgb, npix * sizeof *rgb) == 0);
    printf("smoke rerun: all 6 stages + rgb byte-identical (x2 "
           "in-process)\n");

    d2r_user32_text_reset();
    d2r_mem_destroy(mem);

    free(back);
    free(rgb3);
    free(got);
    free(dtc);
    free(rgbns);
    free(rgb31);
    free(rgb2);
    free(rgb);
    free(wpx);
    free(writer);
    free(hand);
    free(unit_buf);
    free(ctrl_c);
    free(menu_c);
    free(tr_c);
    free(ra_c);
    free(la_c);
    d2r_dc6_free(&ctrl_dc);
    d2r_dc6_free(&menu_dc);
    d2r_dc6_free(&tr_dc);
    d2r_dc6_free(&ra_dc);
    d2r_dc6_free(&la_dc);
    free(tr_b);
    free(ra_b);
    free(la_b);
    free(rf.dbuf);
    free(rf.tbuf);
    d2r_dc6_free(&rf.sheet);
    free(tbl_bytes);
    free(pl2_bytes);
    free(scratch);
    for (int i = 0; i < 6; i++) {
        free(st[i]);
        free(st2[i]);
        free(st31[i]);
        free(stns[i]);
    }
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("town_postcard smoke: OK (%d checks)\n", g_checks);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_authored(argc >= 2 ? argv[1] : "authored_out");
    printf("town_postcard: PASS (%d checks)\n", g_checks);
    return 0;
}
