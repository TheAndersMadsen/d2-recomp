/* dcc_test.c — correctness + robustness for the DCC decoder (d2r/dcc.h).
 *
 * Layers, from absolute to relational:
 *   1. fixture A: a 4x4 / 1-direction / 1-frame DCC whose bytes are written
 *      bit by bit by hand (displacement chains 1,1,1 + 0-terminator, then
 *      16 two-bit pixel codes). Expected pixels were computed on paper from
 *      the stream rules in docs/reversing/GFX_FORMATS.md — anchoring the
 *      decoder against manual arithmetic, plus the verify() property from
 *      formats.md §2 (every declared stream consumed exactly).
 *   2. round-trip: a test-side ENCODER builds valid multi-frame DCCs
 *      (equal-cell bits, partial pixel masks, displacement chains,
 *      unaligned frame boxes) from target images; decoding must reproduce
 *      the images exactly. Encoder and decoder were written from opposite
 *      ends of the spec, so agreement is evidence for both.
 *   3. robustness: truncation at every byte offset + per-byte garbling +
 *      pseudo-random garbage must never crash (ASan/UBSan via make).
 *   4. structural errors: bad signature/tag/counts/offsets, bottom-up
 *      frames => clean error codes.
 *
 * Real-asset smoke (skipped when run without arguments by `make runtime`):
 *   build/dcc_test FILE.dcc PAL.dat OUT_BASE.ppm [dir]
 */
#include "d2r/dcc.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Bit writer (LSB-first, matching the DCC bit order)
 * ------------------------------------------------------------------ */

typedef struct {
    uint8_t buf[1 << 16];
    size_t  bitpos;
} bw;

static void bw_put(bw *w, uint32_t v, unsigned n) {
    assert(n <= 32 && w->bitpos + n <= sizeof w->buf * 8u);
    for (unsigned i = 0; i < n; i++) {
        if ((v >> i) & 1u)
            w->buf[w->bitpos >> 3] |= (uint8_t)(1u << (w->bitpos & 7u));
        w->bitpos++;
    }
}

static void bw_put_signed(bw *w, int32_t v, unsigned n) {
    bw_put(w, (uint32_t)v & (n >= 32 ? 0xFFFFFFFFu : ((1u << n) - 1u)), n);
}

static void bw_bit(bw *w, uint32_t bit) { bw_put(w, bit & 1u, 1); }

/* Append another writer's bits at the current bit position (the DCC
 * sub-streams share one bit continuum — phase is preserved). */
static void bw_append(bw *dst, const bw *src) {
    for (size_t i = 0; i < src->bitpos; i++)
        bw_bit(dst, (src->buf[i >> 3] >> (i & 7u)) & 1u);
}

static void bw_pad_byte(bw *w) {
    while (w->bitpos & 7u) bw_bit(w, 0);
}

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

static void vec_free(vec *v) {
    free(v->buf);
    v->buf = NULL;
    v->len = v->cap = 0;
}

/* ------------------------------------------------------------------ *
 * Fixture A — hand-written bits, paper-computed expectations
 * ------------------------------------------------------------------ */

static void test_fixture_a(void) {
    static const uint8_t k_pal[4] = { 10, 20, 30, 40 };

    bw w;
    memset(&w, 0, sizeof w);

    /* file header (byte aligned): sig, version, ndirs, frames, tag,
     * total size (patched below), direction offset = 19 */
    bw_put(&w, 0x74, 8);
    bw_put(&w, 0x02, 8); /* version */
    bw_put(&w, 0x01, 8); /* directions */
    bw_put(&w, 1, 32);   /* frames per direction */
    bw_put(&w, 1, 32);   /* tag */
    bw_put(&w, 0, 32);   /* total size coded (patched) */
    bw_put(&w, 19, 32);  /* direction[0] byte offset */

    /* direction header */
    bw_put(&w, 0, 32);  /* out size coded */
    bw_put(&w, 2, 2);   /* compression flags: equal-cell stream present */
    bw_put(&w, 0, 4);   /* var0 bits: crazy[0] = 0 */
    bw_put(&w, 3, 4);   /* width bits: crazy[3] = 4 */
    bw_put(&w, 3, 4);   /* height bits: 4 */
    bw_put(&w, 1, 4);   /* xoffset bits: crazy[1] = 1 */
    bw_put(&w, 3, 4);   /* yoffset bits: 4 */
    bw_put(&w, 0, 4);   /* optional-bytes bits: 0 */
    bw_put(&w, 0, 4);   /* coded-bytes bits: 0 */

    /* frame 0 header: 4x4 at x=0, y=3 (box 0,0..4,4), not bottom-up.
     * Field widths come from the crazy table: width/height idx 3 -> 4
     * bits, xoffset idx 1 -> 1 bit, yoffset idx 3 -> 4 bits. */
    bw_put(&w, 4, 4);        /* width */
    bw_put(&w, 4, 4);        /* height */
    bw_put_signed(&w, 0, 1); /* x offset */
    bw_put_signed(&w, 3, 4); /* y offset (bottom anchor) */
    bw_put(&w, 0, 1);        /* bottom-up flag */

    bw_put(&w, 0, 20); /* equal-cell bitstream size: 0 */
    bw_put(&w, 0, 20); /* pixel-mask bitstream size: 0 */

    /* 256-bit valid-palette bitmap: indices 10,20,30,40 */
    for (uint32_t i = 0; i < 256; i++)
        bw_bit(&w, i == 10 || i == 20 || i == 30 || i == 40);

    /* pixel-code/displacement stream. The single 4x4 cell is fresh ->
     * implicit mask 0xF. Chains for raw codes 1,2,3 (code 0 can only
     * appear via the exhausted slot), then a 0-displacement terminator:
     *   stack = [1,2,3], decoded = 3
     *   val[0..3] = stack[2],stack[1],stack[0],0 = 3,2,1,0
     *   pixel codes (2 bit): 0->3, 1->2, 2->1, 3->0
     *   -> palette 40,30,20,10
     */
    bw_put(&w, 1, 4);
    bw_put(&w, 1, 4);
    bw_put(&w, 1, 4);
    bw_put(&w, 0, 4); /* terminator: value == last -> stop, decoded = 3 */
    static const uint8_t k_codes[16] = {
        0, 1, 2, 3,
        3, 2, 1, 0,
        0, 1, 2, 3,
        3, 2, 1, 0,
    };
    for (int i = 0; i < 16; i++) bw_put(&w, k_codes[i], 2);
    bw_pad_byte(&w);

    uint32_t total = (uint32_t)(w.bitpos / 8);
    for (unsigned i = 0; i < 4; i++) w.buf[11 + i] = (uint8_t)(total >> (8u * i));

    d2r_dcc dcc;
    int rc = d2r_dcc_parse(&dcc, w.buf, total);
    assert(rc == D2R_DCC_OK);
    assert(dcc.directions == 1 && dcc.frames_per_direction == 1);
    assert(dcc.version == 2 && dcc.total_size_coded == total);

    d2r_dcc_dir dir;
    rc = d2r_dcc_decode_direction(&dcc, 0, &dir);
    if (rc != D2R_DCC_OK) {
        fprintf(stderr, "fixture A decode failed: %s\n", d2r_dcc_errstr(rc));
        abort();
    }

    assert(dir.width == 4 && dir.height == 4);
    assert(dir.min_x == 0 && dir.min_y == 0);
    assert(dir.palette_count == 4);
    assert(memcmp(dir.palette_map, k_pal, 4) == 0);
    assert(dir.streams_exact == 1);
    assert(dir.pixel_code_read == 48); /* 4x4-bit chains + 16x2-bit codes */

    static const uint8_t k_expect[16] = {
        40, 30, 20, 10,
        10, 20, 30, 40,
        40, 30, 20, 10,
        10, 20, 30, 40,
    };
    assert(dir.frames[0].box_w == 4 && dir.frames[0].box_h == 4);
    assert(dir.frames[0].x_offset == 0 && dir.frames[0].y_offset == 3);
    assert(memcmp(dir.frames[0].pixels, k_expect, 16) == 0);

    d2r_dcc_dir_free(&dir);
    d2r_dcc_free(&dcc);
    puts("dcc: fixture A (hand-written bits) decodes to paper-exact pixels");
}

/* ------------------------------------------------------------------ *
 * Test-side DCC encoder for round-trip oracles
 * ------------------------------------------------------------------ */

static const uint8_t k_crazy[16] = { 0, 1, 2, 4, 6, 8, 10, 12,
                                     14, 16, 20, 24, 26, 28, 30, 32 };

typedef struct {
    uint32_t w, h;
    int32_t  xoff, yoff;
    const uint8_t *img; /* w*h palette indices, top-down */
} enc_frame;

typedef struct {
    uint32_t         nframes;
    const enc_frame *frames;
    const uint8_t   *pal; /* code -> palette index */
    uint32_t         pal_count;
} enc_dir;

static unsigned ubits(uint32_t v) {
    unsigned n = 1;
    while (v > 1u && n < 32) {
        v >>= 1;
        n++;
    }
    return n;
}

static unsigned crazy_index_for(unsigned bits) {
    for (unsigned i = 1; i < 16; i++)
        if (k_crazy[i] >= bits) return i;
    return 15;
}

static uint32_t enc_first(int32_t pos) { return 4u - ((uint32_t)pos & 3u); }

static uint32_t enc_ncells(int32_t pos, uint32_t size) {
    uint32_t first = enc_first(pos);
    int64_t rem = (int64_t)size - (int64_t)first;
    if (rem <= 1) return 1;
    uint32_t tmp = (uint32_t)(rem - 1);
    uint32_t n = 2u + tmp / 4u;
    if ((tmp & 3u) == 0) n--;
    return n;
}

typedef struct {
    int32_t  x, y; /* dir-box relative */
    uint32_t w, h;
} ecell;

typedef struct {
    ecell   *cells;
    uint32_t nw, nh;
} etiles;

/* What the encoder remembers per direction-grid cell. */
typedef struct {
    uint8_t  val[4]; /* current pixel-buffer entry (raw codes)         */
    int      has;
    int32_t  gx, gy; /* geometry of the last cell placed at this pos   */
    uint32_t gw, gh;
    const uint8_t *img; /* that cell's frame image                     */
    int32_t  fx, fy;    /* that frame's box origin (dir-relative)      */
    uint32_t fw;        /* that frame's image width                    */
} egrid;

/* Per-frame record of what pass 1 produced, for pass 2 code emission. */
#define ENC_MAX_CELLS 64
typedef struct {
    uint8_t  created[ENC_MAX_CELLS];
    uint8_t  val[ENC_MAX_CELLS][4];
} frame_log;

static void enc_chain(bw *w, uint32_t v, uint32_t prev) {
    uint32_t dd = v - prev;
    while (dd >= 15) {
        bw_put(w, 15, 4);
        dd -= 15;
    }
    bw_put(w, dd, 4);
}

typedef struct {
    bw     *ec, *pm, *pcd;
    egrid  *grid;
    uint32_t hcc;
    const enc_dir *d;
    uint32_t frame;
    int32_t  minx, miny; /* dir box origin (absolute) */
    frame_log *log;
} enc_ctx;

/* Encode one cell; returns 1 when a pixel-buffer entry was created. */
static int enc_cell(enc_ctx *ctx, const etiles *t, uint32_t ci) {
    const ecell *c = &t->cells[ci];
    const enc_frame *f = &ctx->d->frames[ctx->frame];
    int32_t fx = f->xoff - ctx->minx; /* frame box origin, dir-relative */
    int32_t fy = (f->yoff - (int32_t)f->h + 1) - ctx->miny;
    uint32_t g = (uint32_t)(c->x / 4) + (uint32_t)(c->y / 4) * ctx->hcc;
    egrid *gr = &ctx->grid[g];

    if (gr->has) {
        /* equal-cell candidate: identical geometry + identical pixels */
        int eq = gr->gw == c->w && gr->gh == c->h && gr->gx == c->x &&
                 gr->gy == c->y && gr->img != NULL;
        if (eq) {
            for (uint32_t y = 0; y < c->h && eq; y++) {
                for (uint32_t x = 0; x < c->w; x++) {
                    size_t oo = (size_t)(c->y + (int32_t)y - gr->fy) *
                                    gr->fw +
                                (size_t)(c->x + (int32_t)x - gr->fx);
                    size_t no = (size_t)(c->y + (int32_t)y - fy) * f->w +
                                (size_t)(c->x + (int32_t)x - fx);
                    if (gr->img[oo] != f->img[no]) {
                        eq = 0;
                        break;
                    }
                }
            }
        }
        bw_bit(ctx->ec, (uint32_t)eq);
        if (eq) return 0;
    }

    /* cell pixels as raw codes. Cell coords are direction-relative; the
     * frame image is frame-local, so subtract the frame box origin. */
    uint8_t code[16];
    uint32_t np = c->w * c->h;
    for (uint32_t i = 0; i < np; i++) {
        uint8_t pal_idx =
            f->img[(size_t)(c->y - fy + (int32_t)(i / c->w)) * f->w +
                   (size_t)(c->x - fx + (int32_t)(i % c->w))];
        uint32_t k;
        for (k = 0; k < ctx->d->pal_count; k++)
            if (ctx->d->pal[k] == pal_idx) break;
        assert(k < ctx->d->pal_count); /* fixture bug if missing */
        code[i] = (uint8_t)k;
    }

    uint8_t old[4] = { 0, 0, 0, 0 };
    if (gr->has) memcpy(old, gr->val, 4);

    /* distinct needed codes (fixture constraint: <= 4 per cell) */
    uint8_t needed[4];
    uint32_t nneeded = 0;
    for (uint32_t i = 0; i < np; i++) {
        uint32_t k;
        for (k = 0; k < nneeded; k++)
            if (needed[k] == code[i]) break;
        if (k == nneeded) {
            assert(nneeded < 4);
            needed[nneeded++] = code[i];
        }
    }

    /* Fresh cells always encode as mask 0xF (the decoder implies it).
     * Seen cells: try small masks first; unset slots inherit old values. */
    static const uint8_t k_masks[] = { 0x1, 0x3, 0xF };
    uint32_t ntries = gr->has ? 3u : 1u;
    uint32_t mask = 0xFFFFFFFFu;
    uint8_t newvals[4];
    uint32_t kcount = 0;
    uint8_t final_val[4] = { 0, 0, 0, 0 };

    for (uint32_t mi = 0; mi < ntries && mask == 0xFFFFFFFFu; mi++) {
        uint32_t M = gr->has ? k_masks[mi] : 0xFu;
        uint8_t keep[4];
        for (uint32_t s = 0; s < 4; s++)
            keep[s] = (M & (1u << s)) ? 0xFF : old[s];
        uint32_t nk = 0;
        int ok = 1;
        for (uint32_t k = 0; k < nneeded && ok; k++) {
            int covered = 0;
            for (uint32_t s = 0; s < 4; s++)
                if (keep[s] == needed[k]) covered = 1;
            if (covered) continue;
            /* chains cannot produce 0; code 0 can still be covered by an
             * exhausted (zero-filled) slot, which the final coverage check
             * below verifies. */
            if (needed[k] == 0) continue;
            int dup = 0;
            for (uint32_t j = 0; j < nk; j++)
                if (newvals[j] == needed[k]) dup = 1;
            if (!dup) {
                if (nk >= 4) { ok = 0; break; }
                newvals[nk++] = needed[k];
            }
        }
        if (!ok) continue;
        /* displacement chains only move forward: sort ascending */
        for (uint32_t a = 0; a < nk; a++)
            for (uint32_t b = a + 1; b < nk; b++)
                if (newvals[b] < newvals[a]) {
                    uint8_t t = newvals[a];
                    newvals[a] = newvals[b];
                    newvals[b] = t;
                }

        /* simulate the decoder's val fill */
        uint8_t fv[4];
        int32_t cur = (int32_t)nk - 1;
        for (uint32_t s = 0; s < 4; s++) {
            if (M & (1u << s))
                fv[s] = (cur >= 0) ? newvals[cur--] : 0;
            else
                fv[s] = old[s];
        }
        for (uint32_t k = 0; k < nneeded && ok; k++) {
            int cov = 0;
            for (uint32_t s = 0; s < 4; s++)
                if (fv[s] == needed[k]) cov = 1;
            if (!cov) ok = 0;
        }
        if (!ok) continue;
        if (fv[0] == fv[1]) {
            /* decoder takes the uniform-fill branch: cell must be
             * single-valued with that value */
            for (uint32_t i = 0; i < np && ok; i++)
                if (code[i] != fv[0]) ok = 0;
        } else {
            unsigned bits = (fv[1] != fv[2]) ? 2u : 1u;
            for (uint32_t i = 0; i < np && ok; i++) {
                int cov = 0;
                for (uint32_t s = 0; s < (1u << bits); s++)
                    if (fv[s] == code[i]) cov = 1;
                if (!cov) ok = 0;
            }
        }
        if (!ok) continue;
        mask = M;
        kcount = nk;
        memcpy(final_val, fv, 4);
    }
    assert(mask != 0xFFFFFFFFu); /* fixture could not be encoded */

    if (gr->has) bw_put(ctx->pm, mask, 4);

    /* displacement chains: the decoder reads exactly popcount(mask)
     * chunk-groups unless a chain repeats the previous value, so a
     * 0-terminator is required only when nk leaves set slots unspent. */
    uint32_t prev = 0;
    for (uint32_t j = 0; j < kcount; j++) {
        enc_chain(ctx->pcd, newvals[j], prev);
        prev = newvals[j];
    }
    {
        uint32_t pset = 0;
        for (uint32_t s = 0; s < 4; s++)
            if (mask & (1u << s)) pset++;
        if (kcount < pset) bw_put(ctx->pcd, 0, 4);
    }

    memcpy(gr->val, final_val, 4);
    gr->has = 1;
    gr->gx = c->x;
    gr->gy = c->y;
    gr->gw = c->w;
    gr->gh = c->h;
    gr->img = f->img;
    gr->fx = fx;
    gr->fy = fy;
    gr->fw = f->w;

    /* log for pass 2 */
    assert(ctx->frame < 64 && ci < ENC_MAX_CELLS);
    ctx->log[ctx->frame].created[ci] = 1;
    memcpy(ctx->log[ctx->frame].val[ci], final_val, 4);
    return 1;
}

/* Build a whole 1-direction DCC file from target images (flags = 2). */
static int encode_dcc(vec *out, const enc_dir *d) {
    int64_t minx = INT64_MAX, miny = INT64_MAX, maxx = INT64_MIN,
            maxy = INT64_MIN;
    for (uint32_t f = 0; f < d->nframes; f++) {
        const enc_frame *fr = &d->frames[f];
        if ((int64_t)fr->xoff < minx) minx = fr->xoff;
        if ((int64_t)fr->yoff - (int64_t)fr->h + 1 < miny)
            miny = (int64_t)fr->yoff - (int64_t)fr->h + 1;
        if ((int64_t)fr->xoff + fr->w > maxx) maxx = (int64_t)fr->xoff + fr->w;
        if ((int64_t)fr->yoff + 1 > maxy) maxy = (int64_t)fr->yoff + 1;
    }
    uint32_t W = (uint32_t)(maxx - minx), H = (uint32_t)(maxy - miny);
    uint32_t hcc = 1u + (W - 1u) / 4u, vcc = 1u + (H - 1u) / 4u;

    etiles *tiles = (etiles *)calloc(d->nframes, sizeof(etiles));
    egrid *grid = (egrid *)calloc((size_t)hcc * vcc, sizeof(egrid));
    frame_log *logs =
        (frame_log *)calloc(d->nframes ? d->nframes : 1, sizeof(frame_log));
    bw ec = { { 0 }, 0 }, pm = { { 0 }, 0 }, pcd = { { 0 }, 0 };
    int ok = tiles && grid && logs;

    for (uint32_t f = 0; f < d->nframes && ok; f++) {
        const enc_frame *fr = &d->frames[f];
        int32_t fx = fr->xoff - (int32_t)minx;
        int32_t fy = (fr->yoff - (int32_t)fr->h + 1) - (int32_t)miny;
        tiles[f].nw = enc_ncells(fx, fr->w);
        tiles[f].nh = enc_ncells(fy, fr->h);
        assert((size_t)tiles[f].nw * tiles[f].nh <= ENC_MAX_CELLS);
        tiles[f].cells =
            (ecell *)malloc((size_t)tiles[f].nw * tiles[f].nh * sizeof(ecell));
        ok = tiles[f].cells != NULL;
        if (!ok) break;

        uint32_t *ws = (uint32_t *)malloc(tiles[f].nw * sizeof(uint32_t));
        uint32_t *hs = (uint32_t *)malloc(tiles[f].nh * sizeof(uint32_t));
        ok = ws && hs;
        if (!ok) break;
        uint32_t first = enc_first(fx);
        if (tiles[f].nw == 1) {
            ws[0] = fr->w;
        } else {
            ws[0] = first;
            for (uint32_t i = 1; i < tiles[f].nw - 1; i++) ws[i] = 4;
            ws[tiles[f].nw - 1] = fr->w - first - 4u * (tiles[f].nw - 2u);
        }
        first = enc_first(fy);
        if (tiles[f].nh == 1) {
            hs[0] = fr->h;
        } else {
            hs[0] = first;
            for (uint32_t i = 1; i < tiles[f].nh - 1; i++) hs[i] = 4;
            hs[tiles[f].nh - 1] = fr->h - first - 4u * (tiles[f].nh - 2u);
        }
        uint32_t k = 0;
        int32_t cy = fy;
        for (uint32_t y = 0; y < tiles[f].nh; y++) {
            int32_t cx = fx;
            for (uint32_t x = 0; x < tiles[f].nw; x++) {
                tiles[f].cells[k].x = cx;
                tiles[f].cells[k].y = cy;
                tiles[f].cells[k].w = ws[x];
                tiles[f].cells[k].h = hs[y];
                k++;
                cx += (int32_t)ws[x];
            }
            cy += (int32_t)hs[y];
        }
        free(ws);
        free(hs);

        enc_ctx ctx = { &ec, &pm, &pcd, grid,  hcc,
                        d,    f,   (int32_t)minx, (int32_t)miny, logs };
        uint32_t nc = tiles[f].nw * tiles[f].nh;
        for (uint32_t ci = 0; ci < nc; ci++) {
            (void)enc_cell(&ctx, &tiles[f], ci);
        }
    }

    if (!ok) {
        for (uint32_t f = 0; f < d->nframes; f++) free(tiles[f].cells);
        free(tiles);
        free(grid);
        free(logs);
        return 0;
    }

    /* ---- pass 2: pixel codes in frame/cell order, same lockstep ---- */
    for (uint32_t f = 0; f < d->nframes; f++) {
        const enc_frame *fr = &d->frames[f];
        int32_t fx = fr->xoff - (int32_t)minx;
        int32_t fy = (fr->yoff - (int32_t)fr->h + 1) - (int32_t)miny;
        uint32_t nc = tiles[f].nw * tiles[f].nh;
        for (uint32_t ci = 0; ci < nc; ci++) {
            if (!logs[f].created[ci]) continue; /* equal cell: no codes */
            const ecell *c = &tiles[f].cells[ci];
            const uint8_t *val = logs[f].val[ci];
            if (val[0] == val[1]) continue; /* uniform fill: no codes */
            unsigned bits = (val[1] != val[2]) ? 2u : 1u;
            for (uint32_t y = 0; y < c->h; y++) {
                for (uint32_t x = 0; x < c->w; x++) {
                    uint8_t pal_idx =
                        fr->img[(size_t)(c->y - fy + (int32_t)y) * fr->w +
                                (size_t)(c->x - fx + (int32_t)x)];
                    uint32_t k;
                    for (k = 0; k < d->pal_count; k++)
                        if (d->pal[k] == pal_idx) break;
                    assert(k < d->pal_count);
                    uint32_t j;
                    for (j = 0; j < 4; j++)
                        if (val[j] == (uint8_t)k) break;
                    assert(j < 4);
                    bw_put(&pcd, j, bits);
                }
            }
        }
    }

    /* ---- assemble the file ---- */
    bw w;
    memset(&w, 0, sizeof w);
    bw_put(&w, 0x74, 8);
    bw_put(&w, 0x02, 8); /* version */
    bw_put(&w, 1, 8);    /* directions */
    bw_put(&w, d->nframes, 32);
    bw_put(&w, 1, 32); /* tag */
    bw_put(&w, 0, 32); /* total size coded (patched) */
    uint32_t dir_off = 19u;
    bw_put(&w, dir_off, 32);

    uint32_t maxw = 1, maxh = 1;
    int32_t xmin = INT32_MAX, xmax = INT32_MIN, ymin = INT32_MAX,
            ymax = INT32_MIN;
    for (uint32_t f = 0; f < d->nframes; f++) {
        const enc_frame *fr = &d->frames[f];
        if (fr->w > maxw) maxw = fr->w;
        if (fr->h > maxh) maxh = fr->h;
        if (fr->xoff < xmin) xmin = fr->xoff;
        if (fr->xoff > xmax) xmax = fr->xoff;
        if (fr->yoff < ymin) ymin = fr->yoff;
        if (fr->yoff > ymax) ymax = fr->yoff;
    }
    int32_t xlo = xmin, xhi = xmax;
    int32_t ylo = ymin - (int32_t)maxh + 1, yhi = ymax;
    unsigned xbits = 2, ybits = 2;
    while ((xlo < -(1 << (xbits - 1))) || (xhi > (1 << (xbits - 1)) - 1))
        xbits++;
    while ((ylo < -(1 << (ybits - 1))) || (yhi > (1 << (ybits - 1)) - 1))
        ybits++;
    unsigned widx = crazy_index_for(ubits(maxw));
    unsigned hidx = crazy_index_for(ubits(maxh));
    unsigned xidx = crazy_index_for(xbits);
    unsigned yidx = crazy_index_for(ybits);
    uint32_t width_bits = k_crazy[widx], height_bits = k_crazy[hidx];
    uint32_t xoff_bits = k_crazy[xidx], yoff_bits = k_crazy[yidx];
    assert(width_bits <= 32 && height_bits <= 32);
    assert(xoff_bits <= 32 && yoff_bits <= 32);

    bw_put(&w, 0, 32); /* out size coded */
    bw_put(&w, 2, 2);  /* flags: equal-cell stream, displacement coding */
    bw_put(&w, 0, 4);  /* var0 */
    bw_put(&w, widx, 4);
    bw_put(&w, hidx, 4);
    bw_put(&w, xidx, 4);
    bw_put(&w, yidx, 4);
    bw_put(&w, 0, 4); /* optional */
    bw_put(&w, 0, 4); /* coded */

    for (uint32_t f = 0; f < d->nframes; f++) {
        const enc_frame *fr = &d->frames[f];
        bw_put(&w, fr->w, width_bits);
        bw_put(&w, fr->h, height_bits);
        bw_put_signed(&w, fr->xoff, xoff_bits);
        bw_put_signed(&w, fr->yoff, yoff_bits);
        bw_put(&w, 0, 1); /* bottom-up */
    }

    bw_put(&w, (uint32_t)ec.bitpos, 20);
    bw_put(&w, (uint32_t)pm.bitpos, 20);

    for (uint32_t i = 0; i < 256; i++) {
        uint32_t hit = 0;
        for (uint32_t k = 0; k < d->pal_count; k++)
            if (d->pal[k] == i) hit = 1;
        bw_bit(&w, hit);
    }

    bw_append(&w, &ec);
    bw_append(&w, &pm);
    bw_append(&w, &pcd);
    bw_pad_byte(&w);

    uint32_t total = (uint32_t)(w.bitpos / 8);
    for (unsigned i = 0; i < 4; i++) w.buf[11 + i] = (uint8_t)(total >> (8u * i));
    vec_put(out, w.buf, total);

    for (uint32_t f = 0; f < d->nframes; f++) free(tiles[f].cells);
    free(tiles);
    free(grid);
    free(logs);
    return 1;
}

/* ------------------------------------------------------------------ *
 * Round-trip: encode images, decode, compare exactly
 * ------------------------------------------------------------------ */

static uint32_t g_lcg = 12345;
static uint32_t rnd(uint32_t n) {
    g_lcg = g_lcg * 1103515245u + 12345u;
    return (g_lcg >> 16) % n;
}

static void expect_mem(const char *what, const uint8_t *got,
                       const uint8_t *want, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            fprintf(stderr, "%s: mismatch at %zu (x=%zu y=%zu): got %u want %u\n",
                    what, i, i % 12, i / 12, got[i], want[i]);
            abort();
        }
    }
}

/* Fill an image with per-4x4-cell patterns: 1-4 distinct palette entries
 * per cell (the encoder's fixture constraint). */
static void fill_image(uint8_t *img, uint32_t w, uint32_t h,
                       const uint8_t *pal, uint32_t npal) {
    for (uint32_t cy = 0; cy < h; cy += 4) {
        for (uint32_t cx = 0; cx < w; cx += 4) {
            uint32_t cw = (cx + 4 <= w) ? 4 : w - cx;
            uint32_t ch = (cy + 4 <= h) ? 4 : h - cy;
            uint32_t mode = rnd(10);
            uint8_t vals[4];
            uint32_t nv;
            if (mode < 2) {
                vals[0] = 0;
                nv = 1;
            } else if (mode < 4) {
                vals[0] = pal[rnd(npal)];
                nv = 1;
            } else {
                nv = 2 + rnd(3);
                for (uint32_t k = 0; k < nv; k++) vals[k] = pal[rnd(npal)];
                for (uint32_t k = 0; k < nv; k++)
                    for (uint32_t j = k + 1; j < nv; j++)
                        while (vals[j] == vals[k]) vals[j] = pal[rnd(npal)];
            }
            for (uint32_t y = 0; y < ch; y++)
                for (uint32_t x = 0; x < cw; x++)
                    img[(cy + y) * w + cx + x] = vals[rnd(nv)];
        }
    }
}

static void test_roundtrip(void) {
    static const uint8_t pal[8] = { 0, 9, 17, 33, 64, 100, 177, 254 };

    static uint8_t f0[144], f1[48], f2[48];
    fill_image(f0, 12, 12, pal, 8);
    /* F1: copy of F0's 6x8 region at (2,0), then re-pattern two whole
     * cells (random per-pixel edits could exceed 4 distinct values in a
     * cell, which the format cannot encode). */
    for (uint32_t y = 0; y < 8; y++)
        for (uint32_t x = 0; x < 6; x++) f1[y * 6 + x] = f0[y * 12 + x + 2];
    {
        uint8_t a = pal[rnd(8)], b = pal[rnd(8)], c = pal[rnd(8)];
        while (b == a) b = pal[rnd(8)];
        while (c == a || c == b) c = pal[rnd(8)];
        uint8_t pat[4] = { a, b, c, 0 };
        for (uint32_t y = 4; y < 8; y++)
            for (uint32_t x = 0; x < 2; x++)
                f1[y * 6 + x] = pat[rnd(3)]; /* grid cell (0,1) differs */
    }

    /* F2: 12x4 strip; first cell identical to F0's (equal-cell path) */
    for (uint32_t y = 8; y < 12; y++)
        for (uint32_t x = 0; x < 12; x++)
            f2[(y - 8) * 12 + x] = f0[y * 12 + x];
    {
        uint8_t a = pal[rnd(8)], b = pal[rnd(8)];
        while (b == a) b = pal[rnd(8)];
        for (uint32_t y = 0; y < 4; y++)
            for (uint32_t x = 4; x < 8; x++) f2[y * 12 + x] = (x + y) & 1 ? a : b;
        uint8_t c = pal[rnd(8)], d = pal[rnd(8)];
        while (c == a) c = pal[rnd(8)];
        while (d == c || d == a) d = pal[rnd(8)];
        for (uint32_t y = 0; y < 4; y++)
            for (uint32_t x = 8; x < 12; x++)
                f2[y * 12 + x] = (x + y) & 1 ? c : d;
    }

    enc_frame frames[3] = {
        { 12, 12, 0, 11, f0 },
        { 6, 8, 2, 7, f1 },   /* unaligned first column */
        { 12, 4, 0, 11, f2 }, /* strip overlapping F0's bottom */
    };
    enc_dir d = { 3, frames, pal, 8 };

    vec file = { 0, 0, 0 };
    assert(encode_dcc(&file, &d));

    d2r_dcc dcc;
    int rc = d2r_dcc_parse(&dcc, file.buf, file.len);
    assert(rc == D2R_DCC_OK);
    d2r_dcc_dir dir;
    rc = d2r_dcc_decode_direction(&dcc, 0, &dir);
    if (rc != D2R_DCC_OK) {
        fprintf(stderr, "roundtrip decode failed: %s\n", d2r_dcc_errstr(rc));
        abort();
    }

    assert(dir.width == 12 && dir.height == 12);
    assert(dir.frames_per_direction == 3);
    assert(dir.palette_count == 8);
    assert(memcmp(dir.palette_map, pal, 8) == 0);
    assert(dir.streams_exact == 1);

    for (int i = 0; i < 3; i++) {
        const d2r_dcc_frame *df = &dir.frames[i];
        assert(df->box_w == frames[i].w && df->box_h == frames[i].h);
        assert(df->x_offset == frames[i].xoff);
        assert(df->y_offset == frames[i].yoff);
        assert(df->pixels != NULL);
        expect_mem("roundtrip", df->pixels, frames[i].img,
                   (size_t)df->box_w * df->box_h);
    }

    d2r_dcc_dir_free(&dir);
    d2r_dcc_free(&dcc);
    vec_free(&file);
    puts("dcc: 3-frame round-trip (equal cells, partial masks, unaligned "
         "boxes) exact");
}

/* These fixtures bypass the round-trip encoder so its geometry and stream
 * choices cannot hide decoder mistakes. Every field/code is authored here. */
static void hand_header(bw *w, uint32_t dirs, uint32_t frames) {
    memset(w, 0, sizeof *w);
    bw_put(w, 0x74, 8);
    bw_put(w, 2, 8);
    bw_put(w, dirs, 8);
    bw_put(w, frames, 32);
    bw_put(w, 1, 32);
    bw_put(w, 0, 32);
    for (uint32_t i = 0; i < dirs; i++) bw_put(w, 15 + dirs * 4, 32);
}

static void hand_direction(bw *w, uint32_t flags, const enc_frame *frames,
                           uint32_t count, unsigned offset_index) {
    bw_put(w, 0, 32);
    bw_put(w, flags, 2);
    static const unsigned fields[7] = { 0, 3, 3, 0, 0, 0, 0 };
    for (unsigned i = 0; i < 7; i++)
        bw_put(w, i == 3 || i == 4 ? offset_index : fields[i], 4);
    for (uint32_t i = 0; i < count; i++) {
        bw_put(w, frames[i].w, 4);
        bw_put(w, frames[i].h, 4);
        bw_put_signed(w, frames[i].xoff, k_crazy[offset_index]);
        bw_put_signed(w, frames[i].yoff, k_crazy[offset_index]);
        bw_put(w, 0, 1);
    }
}

static void hand_palette(bw *w, const uint8_t *pal, uint32_t count) {
    for (unsigned i = 0; i < 256; i++) {
        unsigned present = 0;
        for (uint32_t j = 0; j < count; j++) if (pal[j] == i) present = 1;
        bw_bit(w, present);
    }
}

static void hand_parse(bw *w, d2r_dcc *dcc) {
    bw_pad_byte(w);
    assert(d2r_dcc_parse(dcc, w->buf, w->bitpos / 8) == D2R_DCC_OK);
}

static void test_signed_boxes(void) {
    static const enc_frame frames[] = {
        { 1, 1, -1, -1, NULL },
        { 1, 2, INT32_MIN, INT32_MIN + 1, NULL },
        { 1, 1, INT32_MAX, INT32_MAX, NULL },
        { 1, 2, 0, INT32_MIN, NULL }, /* derived top underflows int32 */
        { 0, 1, 0, 0, NULL },
        { 1, 0, 0, 0, NULL },
    };
    static const uint8_t pal[] = { 37 };
    for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++) {
        bw w;
        hand_header(&w, 1, 1);
        hand_direction(&w, 0, &frames[i], 1, i == 0 ? 1 : 15);
        bw_put(&w, 0, 20); /* pixel mask */
        hand_palette(&w, pal, 1);
        bw_put(&w, 0, 4);  /* fresh uniform cell, raw code 0 */
        d2r_dcc dcc;
        hand_parse(&w, &dcc);
        d2r_dcc_dir dir;
        int rc = d2r_dcc_decode_direction(&dcc, 0, &dir);
        if (i < 3) {
            assert(rc == D2R_DCC_OK && dir.streams_exact);
            assert(dir.min_x == frames[i].xoff);
            assert(dir.min_y == (int64_t)frames[i].yoff - frames[i].h + 1);
            for (unsigned j = 0; j < frames[i].h; j++)
                assert(dir.frames[0].pixels[j] == 37);
        } else {
            assert(rc == D2R_DCC_ERR_BAD_DIM && dir.frames == NULL);
        }
        d2r_dcc_dir_free(&dir);
        d2r_dcc_dir_free(&dir);
        d2r_dcc_free(&dcc);
    }
    puts("dcc: signed 1/32-bit offsets, extrema and invalid empty/overflow boxes exact");
}

static void test_moved_equal_cells(void) {
    static const uint8_t pal[] = { 0, 37, 91, 203 };
    static const uint8_t codes[] = { 0, 1, 2, 1, 2, 0, 3, 0, 1 };
    static const uint8_t want[] = { 203, 91, 37, 91, 37, 203, 0, 203, 91 };
    for (unsigned move = 0; move < 4; move++) {
        int right = move == 1 || move == 2;
        enc_frame frames[2] = {
            { 3, 3, right ? -3 : -2, move == 1 ? -1 : 0, NULL },
            { 3, 3, right ? -2 : -3, move == 0 ? -1 : 0, NULL },
        };
        bw w;
        hand_header(&w, 1, 2);
        hand_direction(&w, 2, frames, 2, 3);
        bw_put(&w, 1, 20); /* equal-cell bits */
        bw_put(&w, 0, 20); /* no masks */
        hand_palette(&w, pal, 4);
        bw_put(&w, 1, 1); /* frame 1 reuses frame 0 despite new placement */
        for (unsigned i = 0; i < 4; i++) bw_put(&w, i < 3 ? 1 : 0, 4);
        for (unsigned i = 0; i < 9; i++) bw_put(&w, codes[i], 2);
        d2r_dcc dcc;
        hand_parse(&w, &dcc);
        d2r_dcc_dir dir;
        assert(d2r_dcc_decode_direction(&dcc, 0, &dir) == D2R_DCC_OK);
        assert(dir.streams_exact && dir.equal_cells_read == 1);
        assert(dir.width == 4 && dir.height == (move < 2 ? 4u : 3u));
        assert(dir.frames[0].pixels != dir.frames[1].pixels);
        d2r_dcc_free(&dcc);
        memset(w.buf, 0xFF, sizeof w.buf); /* output owns its storage */
        assert(memcmp(dir.frames[0].pixels, want, sizeof want) == 0);
        assert(memcmp(dir.frames[1].pixels, want, sizeof want) == 0);
        dir.frames[1].pixels[0] = 1;
        assert(dir.frames[0].pixels[0] == 203);
        d2r_dcc_dir_free(&dir);
    }
    /* Equal codes with changed cell size must clear the cell, even when
     * palette_map[0] is opaque rather than index zero. */
    enc_frame frames[2] = { { 4, 4, 0, 3, NULL }, { 3, 3, 0, 2, NULL } };
    bw w;
    hand_header(&w, 1, 2);
    hand_direction(&w, 2, frames, 2, 3);
    bw_put(&w, 1, 20);
    bw_put(&w, 0, 20);
    hand_palette(&w, (const uint8_t[]){ 42 }, 1);
    bw_put(&w, 1, 1);
    bw_put(&w, 0, 4);
    d2r_dcc dcc;
    hand_parse(&w, &dcc);
    d2r_dcc_dir dir;
    assert(d2r_dcc_decode_direction(&dcc, 0, &dir) == D2R_DCC_OK);
    for (unsigned i = 0; i < 16; i++) assert(dir.frames[0].pixels[i] == 42);
    for (unsigned i = 0; i < 9; i++) assert(dir.frames[1].pixels[i] == 0);
    assert(dir.streams_exact);
    d2r_dcc_dir_free(&dir);
    d2r_dcc_free(&dcc);
    puts("dcc: moved equal cells overlap in both axes; resized cells clear; pixels independently owned");
}

static void test_raw_streams(void) {
    static const enc_frame frames[2] = { { 2, 2, -2, -1, NULL },
                                          { 2, 2, -2, -1, NULL } };
    static const uint8_t pal[] = { 0, 37, 91, 203 };
    static const uint8_t raw[] = { 3, 1, 2, 0, 2, 3, 1, 0 };
    static const uint8_t want[2][4] = { { 0, 91, 37, 203 }, { 0, 37, 203, 91 } };
    for (unsigned shortened = 0; shortened < 2; shortened++) {
        bw w;
        hand_header(&w, 1, 2);
        hand_direction(&w, 1, frames, 2, 3);
        bw_put(&w, 4, 20); /* seen-cell mask */
        bw_put(&w, shortened ? 1 : 2, 20); /* encoding bits */
        bw_put(&w, 64, 20); /* raw pixel bits */
        hand_palette(&w, pal, 4);
        assert(w.bitpos % 8 != 0); /* split remains bit phased */
        bw_put(&w, 15, 4); /* all four slots replaced in frame 1 */
        bw_put(&w, shortened ? 1 : 3, shortened ? 1 : 2);
        /* The shortened stream supplies only the first encoding bit. */
        for (unsigned i = 0; i < sizeof raw; i++) bw_put(&w, raw[i], 8);
        for (unsigned i = 0; i < 8; i++) bw_put(&w, i % 4, 2);
        d2r_dcc dcc;
        hand_parse(&w, &dcc);
        d2r_dcc_dir dir;
        int rc = d2r_dcc_decode_direction(&dcc, 0, &dir);
        if (shortened) {
            assert(rc == D2R_DCC_ERR_TRUNCATED && dir.frames == NULL);
        } else {
            assert(rc == D2R_DCC_OK && dir.streams_exact);
            assert(dir.encoding_read == 2 && dir.raw_pixels_read == 64);
            for (unsigned i = 0; i < 2; i++)
                assert(memcmp(dir.frames[i].pixels, want[i], 4) == 0);
        }
        d2r_dcc_dir_free(&dir);
        d2r_dcc_free(&dcc);
    }
    /* A displacement code 256 must be rejected before uint8 narrowing. */
    bw w;
    enc_frame frame = { 1, 1, 0, 0, NULL };
    hand_header(&w, 1, 1);
    hand_direction(&w, 0, &frame, 1, 3);
    bw_put(&w, 0, 20);
    hand_palette(&w, (const uint8_t[]){ 0 }, 1);
    enc_chain(&w, 256, 0);
    bw_put(&w, 0, 4);
    d2r_dcc dcc;
    hand_parse(&w, &dcc);
    d2r_dcc_dir dir;
    assert(d2r_dcc_decode_direction(&dcc, 0, &dir) == D2R_DCC_ERR_OVERFLOW);
    assert(dir.frames == NULL);
    d2r_dcc_dir_free(&dir);
    d2r_dcc_free(&dcc);
    puts("dcc: raw streams retain bit phase; substreams and palette codes stay bounded");
}

static void test_direction_boundaries(void) {
    enc_frame frame = { 4, 4, 0, 3, NULL };
    bw w;
    hand_header(&w, 2, 1);
    hand_direction(&w, 0, &frame, 1, 3);
    bw_put(&w, 0, 20);
    hand_palette(&w, (const uint8_t[]){ 0, 1, 2, 3 }, 4);
    for (unsigned i = 0; i < 4; i++) bw_put(&w, i < 3 ? 1 : 0, 4);
    /* Missing 16 pixel codes. The next direction cannot supply them. */
    bw_pad_byte(&w);
    uint32_t second = (uint32_t)(w.bitpos / 8);
    for (unsigned i = 0; i < 4; i++) w.buf[19 + i] = (uint8_t)(second >> (8u * i));
    hand_direction(&w, 0, &frame, 1, 3);
    bw_put(&w, 0, 20);
    hand_palette(&w, (const uint8_t[]){ 17 }, 1);
    bw_put(&w, 0, 4);
    d2r_dcc dcc;
    hand_parse(&w, &dcc);
    d2r_dcc_dir dir;
    assert(d2r_dcc_decode_direction(&dcc, 0, &dir) == D2R_DCC_ERR_OVERFLOW);
    assert(dir.frames == NULL);
    assert(d2r_dcc_decode_direction(&dcc, 1, &dir) == D2R_DCC_OK);
    for (unsigned i = 0; i < 16; i++) assert(dir.frames[0].pixels[i] == 17);
    d2r_dcc_dir_free(&dir);
    d2r_dcc_free(&dcc);

    /* Three slots in reverse payload order, including a shared offset. */
    hand_header(&w, 3, 1);
    hand_direction(&w, 0, &frame, 1, 3);
    bw_put(&w, 0, 20);
    hand_palette(&w, (const uint8_t[]){ 41 }, 1);
    bw_put(&w, 0, 4);
    bw_pad_byte(&w);
    second = (uint32_t)(w.bitpos / 8);
    hand_direction(&w, 0, &frame, 1, 3);
    bw_put(&w, 0, 20);
    hand_palette(&w, (const uint8_t[]){ 79 }, 1);
    bw_put(&w, 0, 4);
    uint32_t offsets[3] = { second, 27, second };
    for (unsigned i = 0; i < 3; i++)
        for (unsigned j = 0; j < 4; j++)
            w.buf[15 + i * 4 + j] = (uint8_t)(offsets[i] >> (8u * j));
    hand_parse(&w, &dcc);
    for (unsigned i = 0; i < 3; i++) {
        assert(d2r_dcc_decode_direction(&dcc, i, &dir) == D2R_DCC_OK);
        assert(dir.streams_exact);
        for (unsigned j = 0; j < 16; j++)
            assert(dir.frames[0].pixels[j] == (i == 1 ? 41 : 79));
        d2r_dcc_dir_free(&dir);
    }
    d2r_dcc_free(&dcc);
    assert(d2r_dcc_decode_direction(&dcc, 0, &dir) == D2R_DCC_ERR_ARG);
    assert(dir.frames == NULL);
    uint8_t *bytes = (uint8_t *)1;
    size_t len = 1;
    memset(&dcc, 0xA5, sizeof dcc);
    assert(d2r_dcc_from_file(&dcc, "", &bytes, &len) == D2R_DCC_ERR_TRUNCATED);
    assert(bytes == NULL && len == 0 && dcc.data == NULL);
    d2r_dcc_free(&dcc);
    puts("dcc: a truncated direction cannot consume the following direction");
    puts("dcc: reordered/shared direction offsets decode independently; freed inputs rejected");
}

/* ------------------------------------------------------------------ *
 * Robustness: truncation + garbling + random garbage
 * ------------------------------------------------------------------ */

static void dcc_exercise(const uint8_t *buf, size_t len) {
    d2r_dcc dcc;
    if (d2r_dcc_parse(&dcc, buf, len) != D2R_DCC_OK) return;
    for (uint32_t i = 0; i < dcc.directions; i++) {
        d2r_dcc_dir dir;
        if (d2r_dcc_decode_direction(&dcc, i, &dir) == D2R_DCC_OK)
            d2r_dcc_dir_free(&dir);
    }
    d2r_dcc_free(&dcc);
}

static void test_fuzz(void) {
    static const uint8_t pal[8] = { 0, 9, 17, 33, 64, 100, 177, 254 };
    static uint8_t f0[144];
    fill_image(f0, 12, 12, pal, 8);
    enc_frame frames[1] = { { 12, 12, 0, 11, f0 } };
    enc_dir d = { 1, frames, pal, 8 };
    vec file = { 0, 0, 0 };
    assert(encode_dcc(&file, &d));
    assert(file.len > 32);

    for (size_t len = 0; len <= file.len; len++) dcc_exercise(file.buf, len);

    static const uint8_t garble[] = { 0x00, 0x01, 0x0F, 0x74, 0xFF, 0x20 };
    for (size_t off = 0; off < file.len; off++) {
        for (size_t g = 0; g < sizeof garble; g++) {
            uint8_t saved = file.buf[off];
            file.buf[off] = garble[g];
            dcc_exercise(file.buf, file.len);
            file.buf[off] = saved;
        }
    }

    for (int iter = 0; iter < 300; iter++) {
        uint32_t len = rnd(400) + 1;
        uint8_t buf[400];
        for (uint32_t i = 0; i < len; i++) buf[i] = (uint8_t)rnd(256);
        buf[0] = 0x74;
        dcc_exercise(buf, len);
    }

    vec_free(&file);
    puts("dcc: truncation+garble at every byte + random garbage: no crash");
}

/* ------------------------------------------------------------------ *
 * Structural errors
 * ------------------------------------------------------------------ */

static void test_structural(void) {
    uint8_t buf[64];
    memset(buf, 0, sizeof buf);
    buf[0] = 0x73; /* bad signature */
    buf[1] = 2;
    buf[2] = 1;
    memcpy(buf + 3, "\1\0\0\0", 4);
    memcpy(buf + 7, "\1\0\0\0", 4);
    memcpy(buf + 15, "\12\0\0\0", 4);
    d2r_dcc dcc;
    assert(d2r_dcc_parse(&dcc, buf, sizeof buf) == D2R_DCC_ERR_SIGNATURE);

    buf[0] = 0x74;
    memcpy(buf + 7, "\7\0\0\0", 4); /* bad tag */
    assert(d2r_dcc_parse(&dcc, buf, sizeof buf) == D2R_DCC_ERR_TAG);

    memcpy(buf + 7, "\1\0\0\0", 4);
    buf[2] = 0;
    assert(d2r_dcc_parse(&dcc, buf, sizeof buf) == D2R_DCC_ERR_BAD_COUNT);
    buf[2] = 65;
    assert(d2r_dcc_parse(&dcc, buf, sizeof buf) == D2R_DCC_ERR_BAD_COUNT);
    buf[2] = 1;
    memcpy(buf + 3, "\0\0\0\0", 4);
    assert(d2r_dcc_parse(&dcc, buf, sizeof buf) == D2R_DCC_ERR_BAD_COUNT);
    memcpy(buf + 3, "\1\0\0\0", 4);
    memcpy(buf + 15, "\xFF\xFF\0\0", 4);
    assert(d2r_dcc_parse(&dcc, buf, sizeof buf) == D2R_DCC_ERR_BAD_OFFSET);
    assert(d2r_dcc_parse(&dcc, buf, 10) == D2R_DCC_ERR_TRUNCATED);

    /* A bottom-up frame must be refused cleanly (fixture-A clone with the
     * offending bit set). */
    bw w;
    memset(&w, 0, sizeof w);
    bw_put(&w, 0x74, 8);
    bw_put(&w, 2, 8);
    bw_put(&w, 1, 8);
    bw_put(&w, 1, 32);
    bw_put(&w, 1, 32);
    bw_put(&w, 0, 32);
    bw_put(&w, 19, 32);
    bw_put(&w, 0, 32); /* outsize */
    bw_put(&w, 2, 2);
    for (int i = 0; i < 7; i++) bw_put(&w, 0, 4); /* all field widths 0 */
    bw_put(&w, 1, 1); /* BOTTOM-UP */
    bw_put(&w, 0, 20);
    bw_put(&w, 0, 20);
    for (int i = 0; i < 256; i++) bw_bit(&w, 0);
    bw_pad_byte(&w);
    uint32_t total = (uint32_t)(w.bitpos / 8);
    d2r_dcc dcc2;
    assert(d2r_dcc_parse(&dcc2, w.buf, total) == D2R_DCC_OK);
    d2r_dcc_dir dir;
    assert(d2r_dcc_decode_direction(&dcc2, 0, &dir) ==
           D2R_DCC_ERR_UNSUPPORTED);
    d2r_dcc_free(&dcc2);

    puts("dcc: structural errors reported cleanly");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke
 * ------------------------------------------------------------------ */

static int smoke(int argc, char **argv) {
    if (argc < 4) return 0;
    const char *dcc_path = argv[1];
    const char *pal_path = argv[2];
    const char *ppm_base = argv[3];
    uint32_t dirno = argc > 4 ? (uint32_t)strtoul(argv[4], NULL, 0) : 0;

    uint8_t palbuf[768];
    FILE *pf = fopen(pal_path, "rb");
    if (!pf || fread(palbuf, 1, 768, pf) != 768) {
        fprintf(stderr, "smoke: cannot read palette %s (skipped)\n", pal_path);
        if (pf) fclose(pf);
        return 0;
    }
    fclose(pf);
    uint32_t rgbpal[256];
    for (int i = 0; i < 256; i++) {
        rgbpal[i] = 0xFF000000u | ((uint32_t)palbuf[i * 3] << 16) |
                    ((uint32_t)palbuf[i * 3 + 1] << 8) | palbuf[i * 3 + 2];
    }

    uint8_t *bytes = NULL;
    size_t len = 0;
    d2r_dcc dcc;
    int rc = d2r_dcc_from_file(&dcc, dcc_path, &bytes, &len);
    if (rc != D2R_DCC_OK) {
        fprintf(stderr, "smoke: %s: %s\n", dcc_path, d2r_dcc_errstr(rc));
        return 1;
    }
    printf("smoke dcc %s: v%u dirs=%u frames/dir=%u total_size_coded=%u\n",
           dcc_path, dcc.version, dcc.directions, dcc.frames_per_direction,
           dcc.total_size_coded);
    if (dirno >= dcc.directions) dirno = 0;

    d2r_dcc_dir d;
    rc = d2r_dcc_decode_direction(&dcc, dirno, &d);
    if (rc != D2R_DCC_OK) {
        fprintf(stderr, "smoke: direction %u: %s\n", dirno,
                d2r_dcc_errstr(rc));
        d2r_dcc_free(&dcc);
        free(bytes);
        return 1;
    }
    printf("  dir %u: box %ux%u at (%d,%d) palette=%u streams_exact=%d "
           "(ec %u/%u pm %u/%u et %u/%u rp %u/%u pcd %llu bits)\n",
           dirno, d.width, d.height, d.min_x, d.min_y, d.palette_count,
           d.streams_exact, d.equal_cells_read, d.equal_cells_decl,
           d.pixel_mask_read, d.pixel_mask_decl, d.encoding_read,
           d.encoding_decl, d.raw_pixels_read, d.raw_pixels_decl,
           (unsigned long long)d.pixel_code_read);

    for (uint32_t f = 0; f < d.frames_per_direction; f++) {
        const d2r_dcc_frame *fr = &d.frames[f];
        if (!fr->pixels) continue;
        char path[512];
        snprintf(path, sizeof path, "%s.d%u.f%02u.ppm", ppm_base, dirno, f);
        FILE *o = fopen(path, "wb");
        if (!o) {
            perror(path);
            continue;
        }
        fprintf(o, "P6\n%u %u\n255\n", fr->box_w, fr->box_h);
        for (size_t i = 0; i < (size_t)fr->box_w * fr->box_h; i++) {
            uint32_t c = rgbpal[fr->pixels[i]];
            uint8_t rgb[3] = { (uint8_t)c, (uint8_t)(c >> 8),
                               (uint8_t)(c >> 16) };
            fwrite(rgb, 1, 3, o);
        }
        fclose(o);
        if (f < 4 || f == d.frames_per_direction - 1)
            printf("  frame %u: box %ux%u at dir(%d,%d) -> %s idxhash=%08x\n",
                   f, fr->box_w, fr->box_h, fr->min_x, fr->min_y, path,
                   fnv1a(fr->pixels, (size_t)fr->box_w * fr->box_h));
    }
    if (d.frames_per_direction > 5)
        printf("  ... (%u frames total written)\n", d.frames_per_direction);

    d2r_dcc_dir_free(&d);
    d2r_dcc_free(&dcc);
    free(bytes);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 4) return smoke(argc, argv);
    test_fixture_a();
    test_roundtrip();
    test_signed_boxes();
    test_moved_equal_cells();
    test_raw_streams();
    test_direction_boundaries();
    test_fuzz();
    test_structural();
    puts("runtime dcc: PASS");
    return 0;
}
