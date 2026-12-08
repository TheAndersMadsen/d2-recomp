#!/usr/bin/env python3
"""End-to-end menu-text render over REAL game strings (wave 44 glm2-menu-text-e2e).

Drives the REAL, landed text pipeline — runtime/src/tbl.c (string-TBL
reader) -> font_tbl.c -> dc6.c -> font_raster.c -> raster.c — over REAL
string TBLs from the tbl-real-verify staging (build/glm2-tbl-real-verify/,
READ-ONLY; see docs/fleet/TBL_REAL_VERIFY.md), and emits PPM + FNV-1a
evidence per rendered string under build/glm2-menu-text-e2e/ (gitignored).

Real-tier honesty: the STRINGS are real game strings, read by the real
tbl.c through its record-order ITERATION (d2r_tbl_at) — the sdbm hash-path
name lookup is REFUTED on real files (0/57,174), so lookup is NOT used.
The FONT is AUTHORED (font .tbl + DC6 sheet fixtures built bit-exactly by
the generated harness, glyphs for 0x20..0x7E with a non-identity
code->frame permutation); real font files' glyph rendering is verified
separately by the font-tbl/dc6 lanes.

Composition truth is hand-derivable (documented formulas in HARNESS_C and
MENU_TEXT_E2E.md): glyph frame pixel (x, y) = 0 for code 0x20, else
0x20 + (code*7 + x*3 + y*11) % 0xDF; record width is the advance; frames
draw top-aligned at the pen; index 0 is transparent.  The Python side
recomputes every expected surface byte from the same formulas plus the
real string bytes it reads ITSELF (an independent mini-reader of the
documented TBL layout, mirroring d2r_tbl_at), so every rendered glyph
cell is checked against font-record x frame pixels.

Harness (generated per run, not tracked; links ONLY tbl.c + font_tbl.c +
dc6.c + font_raster.c + raster.c + palette.c + address_space.c) prints
token-keyed TSV rows carrying NO game bytes: record numbers, lengths,
metrics and hashes only.  Miss handling: the code 0x7F is deliberately
absent from the authored font, so injected-miss renders exercise BOTH
fallbacks (MISS_SKIP draws nothing and advances 0; MISS_STOP ends the
string at the miss).

Skips are SKIP, never FAIL, when the real staging is absent.  Run:
    python3 tests/glm_wave2/menu_text_e2e_test.py [-v]
"""
from __future__ import annotations

import os
import shutil
import struct
import subprocess
import unittest
import uuid
from datetime import datetime
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

STAGING = Path(os.environ.get(
    "MENU_TEXT_STAGING",
    str(REPO / "build/glm2-tbl-real-verify/run-001/tbl")))
OUTBASE = REPO / "build/glm2-menu-text-e2e"

# Real TBLs under the READ-ONLY staging (d2data eng string.tbl count is a
# documented fact of docs/fleet/TBL_REAL_VERIFY.md, pinned as a regression).
TABLES = [
    ("eng_string", "d2data__data__local__lng__eng__string.tbl", 5391),
    ("eng_patch", "d2exp__data__local__lng__eng__patchstring.tbl", None),
]
N_STRINGS = 8
MIN_LEN, MAX_LEN = 4, 28

# Shared constants with the generated harness (kept literally in sync).
# SUR_BG is deliberately OUTSIDE the authored pattern's 0x20..0xFE index
# range, so a rendered index can never masquerade as untouched background.
SUR_W, SUR_H, SUR_BG = 320, 40, 0x0A
PEN_X, PEN_Y = 8, 8
FONT_LO, FONT_COUNT = 0x20, 95  # codes 0x20..0x7E
MISS_CODE = 0x7F                # deliberately absent from the font

HEADER_SIZE, NODE_SIZE = 21, 17  # string-TBL layout (d2r/tbl.h)


# ------------------------------------------------------------------------ #
# Independent truth model (pure Python, hand-derivable)                    #
# ------------------------------------------------------------------------ #

def fnv1a64(data: bytes) -> int:
    """FNV-1a, 64-bit (the evidence hash used on both sides)."""
    h = 0xCBF29CE484222325
    for b in data:
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def glyph_metrics(code: int) -> tuple[int, int]:
    """(width == advance, height) of the authored glyph for `code`."""
    return 3 + code % 4, 7 + ((code >> 2) % 2)


def frame_of(slot: int) -> int:
    """Non-identity code-slot -> DC6 frame permutation (gcd(7, 95) == 1)."""
    return (7 * slot) % FONT_COUNT


def owner_slot(frame: int) -> int:
    """Inverse of frame_of (68 == 7^-1 mod 95): the record slot owning
    `frame`.  owner_slot(frame_of(s)) == s, so the frame a record
    references always carries its own code's pattern — the permutation
    lives only in the frame indices stored in the file."""
    return (frame * 68) % FONT_COUNT


def frame_pixel(code: int, x: int, y: int) -> int:
    """The authored glyph cell: 0x20 (space) fully transparent, else an
    opaque index in 0x20..0xFE (never the transparent index 0)."""
    if code == 0x20:
        return 0x00
    return 0x20 + (code * 7 + x * 3 + y * 11) % 0xDF


def frame_bytes(code: int) -> bytes:
    w, h = glyph_metrics(code)
    return bytes(frame_pixel(code, x, y) for y in range(h) for x in range(w))


def compose(codes):
    """Compose truth: font-record x frame pixels, hand-derivable.

    Renders `codes` (a code list WITHOUT miss codes -- the caller applies
    the miss policy by truncating/deleting first) at (PEN_X, PEN_Y) on the
    background surface: top-aligned whole frames, advance = record width,
    index 0 skipped.  Returns (surface bytearray, cells, width, height).
    """
    surf = bytearray([SUR_BG]) * (SUR_W * SUR_H)
    pen, cells, width, height = PEN_X, 0, 0, 0
    for c in codes:
        w, h = glyph_metrics(c)
        for yy in range(h):
            for xx in range(w):
                idx = frame_pixel(c, xx, yy)
                if idx == 0:
                    continue
                px, py = pen + xx, PEN_Y + yy
                if 0 <= px < SUR_W and 0 <= py < SUR_H:
                    surf[py * SUR_W + px] = idx
        pen += w
        width += w
        cells += 1
        height = max(height, h)
    return surf, cells, width, height


def ppm_bytes(surf) -> bytes:
    """Grayscale-identity palette (index -> r=g=b=index) P6 PPM."""
    payload = bytes(b for i in surf for b in (i, i, i))
    return b"P6\n%d %d\n255\n" % (SUR_W, SUR_H) + payload


def iter_records(data: bytes):
    """Documented-layout mini-reader mirroring d2r_tbl_at's iteration:
    yields (n, record_number, value_bytes); value None = inactive record
    (d2r_tbl_at: ERR_NOT_FOUND).  Never uses the (refuted) hash path."""
    count, = struct.unpack_from("<H", data, 2)
    for n in range(count):
        slot, = struct.unpack_from("<H", data, HEADER_SIZE + 2 * n)
        base = HEADER_SIZE + 2 * count + NODE_SIZE * slot
        if not data[base]:
            yield n, None, None
            continue
        record, = struct.unpack_from("<H", data, base + 1)
        key_off, val_off = struct.unpack_from("<II", data, base + 7)
        val_len, = struct.unpack_from("<H", data, base + 15)
        yield n, record, data[val_off:val_off + val_len - 1]


def select_strings(data: bytes, ns: int,
                   min_len: int = MIN_LEN, max_len: int = MAX_LEN):
    """The deterministic selection the harness implements: the first `ns`
    records in iteration order whose value is min_len..max_len printable
    ASCII bytes (0x20..0x7E)."""
    out = []
    for _n, record, val in iter_records(data):
        if val is None or not (min_len <= len(val) <= max_len):
            continue
        if not all(0x20 <= b <= 0x7E for b in val):
            continue
        out.append((record, val))
        if len(out) == ns:
            break
    return out


def build_synthetic_tbl(records, inactive=()):
    """Authored string TBL per the documented layout (tbl_real_verify_test
    pattern): sdbm-free (iteration-only), NUL-inclusive value lengths,
    absolute offsets, hash_size = count + 1."""
    count = len(records)
    hash_size = count + 1
    slots = list(range(count))  # identity: record n lives in slot n
    blob_off = HEADER_SIZE + 2 * count + NODE_SIZE * hash_size
    blob, nodes = bytearray(), bytearray(NODE_SIZE * hash_size)
    for n, (key, val) in enumerate(records):
        kb = key.encode("ascii") + b"\0"
        vb = val.encode("ascii") + b"\0"
        key_off = blob_off + len(blob)
        blob += kb
        val_off = blob_off + len(blob)
        blob += vb
        base = slots[n] * NODE_SIZE
        nodes[base] = 0 if n in inactive else 1  # Active
        struct.pack_into("<HIIIH", nodes, base + 1,
                         n, 0, key_off, val_off, len(vb))
    head = struct.pack("<HHIBIII", 0, count, hash_size, 1,
                       blob_off, hash_size, 0)  # FileSize patched below
    out = bytearray(head + struct.pack(f"<{count}H", *slots) + nodes + blob)
    struct.pack_into("<I", out, 17, len(out))  # declared FileSize
    return bytes(out)


# ------------------------------------------------------------------------ #
# The generated C harness (NOT tracked; built into the per-run dir)        #
# ------------------------------------------------------------------------ #

HARNESS_C = r"""
/* menu_text_harness.c — generated by
 * tests/glm_wave2/menu_text_e2e_test.py (wave 44 glm2-menu-text-e2e).
 * NOT tracked; lives (with all PPM evidence) under build/.
 *
 * End-to-end drive of the REAL text pipeline over ONE REAL string TBL:
 *
 *   d2r_tbl_open(real file)
 *     -> d2r_tbl_at ITERATION (record order; the sdbm hash-path name
 *        lookup is REFUTED on real files — docs/fleet/TBL_REAL_VERIFY.md
 *        — and is never used here)
 *     -> first NS records whose value is MIN_LEN..MAXLEN printable ASCII
 *     -> authored font fixture (font .tbl + 95-frame DC6 sheet, both
 *        built bit-exactly here; NO Blizzard bytes)
 *     -> d2r_font_raster_text onto an authored 320x40 background surface
 *     -> FNV-1a-64 of the index surface + P6 PPM (grayscale) per render.
 *
 * Composition truth (mirrored EXACTLY by the Python side):
 *   glyph slot i (0-based) covers code 0x20+i; record width = advance =
 *   3 + code%4; record/frame height = 7 + (code>>2)%2; DC6 frame =
 *   (7*i)%95 (non-identity permutation, honored verbatim by font_raster);
 *   frame pixel (x,y) = 0x00 for code 0x20 (space, fully transparent),
 *   else 0x20 + (code*7 + x*3 + y*11) % 0xDF (never 0).
 *
 * Miss handling: code 0x7F has NO font record.  Each selected string is
 * rendered three ways: "asis" (all codes resolve), "skip" (the code at
 * vlen/2 replaced by 0x7F, MISS_SKIP: nothing drawn, advance 0) and
 * "stop" (same codes, MISS_STOP: the string ends at the miss).
 *
 * Stdout carries NO game bytes (record numbers, lengths, metrics, hashes
 * only).  TSV rows (TAB-separated, first token keyed):
 *   tbl<T>count<T>active
 *   frame<T>index<T>ownercode<T>w<T>h<T>fnv
 *       (d2r_dc6_decode_frame evidence; the frame at index f carries the
 *       pattern of owner code 0x20 + (f*68)%95, 68 = 7^-1 mod 95)
 *   sel<T>i<T>record<T>vlen
 *   ppm<T>i<T>variant<T>basename<T>fnv<T>rgbfnv<T>cells<T>misses<T>
 *       width<T>height
 *   done<T>selected
 *
 * Usage: menu_text_harness OUTDIR TBLPATH NS MAXLEN TAG
 */
#include "d2r/tbl.h"
#include "d2r/font_tbl.h"
#include "d2r/dc6.h"
#include "d2r/font_raster.h"
#include "d2r/raster.h"
#include "d2r/video_driver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define SUR_W      320u
#define SUR_H      40u
#define SUR_BG     0x0A   /* outside the pattern range: no BG collisions */
#define PEN_X      8
#define PEN_Y      8
#define FONT_COUNT 95u   /* codes 0x20..0x7E */
#define MISS_CODE  0x7F
#define MIN_LEN    4u
#define MAX_CODES  256u
#define SCRATCH_LEN 256u

static uint64_t fnv1a64(const uint8_t *p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

static uint32_t glyph_w(uint16_t code) { return 3u + (uint32_t)(code % 4u); }
static uint32_t glyph_h(uint16_t code) {
    return 7u + (uint32_t)((code >> 2) % 2u);
}
static uint16_t frame_of(unsigned slot) {
    return (uint16_t)((7u * slot) % FONT_COUNT);
}
/* Inverse mapping (68 == 7^-1 mod 95): which record slot owns frame f.
 * owner_of(frame_of(s)) == s, so the frame a record references always
 * carries ITS OWN code's pattern — the permutation lives only in the
 * frame indices stored in the file. */
static uint16_t owner_of(unsigned frame) {
    return (uint16_t)(0x20u + (frame * 68u) % FONT_COUNT);
}
static uint8_t frame_pixel(uint16_t code, uint32_t x, uint32_t y) {
    if (code == 0x20u) return 0x00;
    return (uint8_t)(0x20u + (uint32_t)(code * 7u + x * 3u + y * 11u) %
                                  0xDFu);
}

/* ---------------- fixture writer: font .tbl (authored) --------------- */

static void put_u16(uint8_t *b, size_t off, uint16_t v) {
    b[off] = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)(v >> 8);
}

static size_t build_font_tbl(uint8_t *b, size_t cap) {
    unsigned i;
    if (12u + FONT_COUNT * 14u > cap) return 0;
    b[0] = 'W'; b[1] = 'o'; b[2] = 'o'; b[3] = '!'; b[4] = 0x01;
    put_u16(b, 4, 1);                     /* version                     */
    b[6] = 0x00; b[7] = 0x00; b[8] = 0x00; b[9] = 0x01; /* locale       */
    b[10] = 10;                           /* header height               */
    b[11] = 20;                           /* header width                */
    for (i = 0; i < FONT_COUNT; i++) {
        uint16_t code = (uint16_t)(0x20u + i);
        uint8_t *r = b + 12u + i * 14u;
        put_u16(r, 0, code);
        r[2] = 0;
        r[3] = (uint8_t)glyph_w(code);    /* width == advance            */
        r[4] = (uint8_t)glyph_h(code);
        r[5] = 1;                         /* present                     */
        r[6] = 0; r[7] = 0;
        put_u16(r, 8, frame_of(i));       /* DC6 frame (non-identity)    */
        r[10] = 0; r[11] = 0; r[12] = 0; r[13] = 0;
    }
    return 12u + FONT_COUNT * 14u;
}

/* ---------------- fixture writer: DC6 sheet (authored) --------------- */
/* Same house pattern as runtime/../font_raster_test.c: bottom-up rows,
 * proper RLE runs, patched absolute frame pointers.                    */

typedef struct { uint8_t *buf; size_t len, cap; } vec;

static void vec_reserve(vec *v, size_t need) {
    if (v->len + need <= v->cap) return;
    {
        size_t cap = (v->len + need) * 2 + 64;
        uint8_t *nb = realloc(v->buf, cap);
        if (nb == NULL) {
            fprintf(stderr, "harness: out of memory\n");
            exit(2);
        }
        v->buf = nb;
        v->cap = cap;
    }
}

static void vec_put(vec *v, const void *p, size_t n) {
    vec_reserve(v, n);
    memcpy(v->buf + v->len, p, n);
    v->len += n;
}

static void vec_u32(vec *v, uint32_t x) {
    uint8_t b[4];
    unsigned i;
    for (i = 0; i < 4; i++) b[i] = (uint8_t)(x >> (8u * i));
    vec_put(v, b, sizeof b);
}

static void rle_row(vec *v, const uint8_t *row, uint32_t w) {
    uint32_t x = 0;
    while (x < w) {
        uint32_t run = 1;
        while (x + run < w && run < 127 &&
               (row[x] == 0) == (row[x + run] == 0))
            run++;
        if (row[x] == 0) {
            uint8_t b = (uint8_t)(0x80u | run);
            vec_put(v, &b, 1);
        } else {
            uint8_t b = (uint8_t)run;
            vec_put(v, &b, 1);
            vec_put(v, row + x, run);
        }
        x += run;
    }
    { uint8_t end = 0x80; vec_put(v, &end, 1); }
}

static uint8_t sheet_px[FONT_COUNT][64];      /* <= 6x8 cells per frame */
static uint32_t frame_w[FONT_COUNT], frame_h[FONT_COUNT];
static size_t sheet_off[FONT_COUNT];

static size_t build_sheet(uint8_t *out, size_t cap) {
    vec head = { NULL, 0, 0 }, data = { NULL, 0, 0 };
    size_t ptr_at, total, i;
    /* Frame frame_of(i) carries the pattern of code 0x20+i (its owner),
     * so a record render shows its own code's pixels — see owner_of. */
    for (i = 0; i < FONT_COUNT; i++) {
        unsigned f = frame_of(i);
        uint16_t code = (uint16_t)(0x20u + i);
        uint32_t w = glyph_w(code), h = glyph_h(code), x, y;
        frame_w[f] = w;
        frame_h[f] = h;
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                sheet_px[f][y * 8u + x] = frame_pixel(code, x, y);
    }
    vec_u32(&head, 6);   /* version                                       */
    vec_u32(&head, 1);   /* flags                                         */
    vec_u32(&head, 1);   /* encoding                                      */
    vec_u32(&head, 0);   /* termination                                   */
    vec_u32(&head, 1);   /* directions                                    */
    vec_u32(&head, FONT_COUNT);
    ptr_at = head.len;
    for (i = 0; i < FONT_COUNT; i++) vec_u32(&head, 0); /* patched later */

    for (i = 0; i < FONT_COUNT; i++) {
        uint32_t w = frame_w[i], h = frame_h[i], y;
        size_t count_at, rle_at;
        sheet_off[i] = data.len;
        vec_u32(&data, 0);               /* flipped: bottom-up storage   */
        vec_u32(&data, w);
        vec_u32(&data, h);
        vec_u32(&data, 0);               /* offset x                     */
        vec_u32(&data, 0);               /* offset y                     */
        vec_u32(&data, 0);               /* unknown                      */
        vec_u32(&data, 0);               /* next block                   */
        count_at = data.len;
        vec_u32(&data, 0);               /* length, patched              */
        rle_at = data.len;
        for (y = h; y-- > 0;)            /* bottom-up                    */
            rle_row(&data, sheet_px[i] + (size_t)y * 8u, w);
        {
            uint8_t b[4];
            uint32_t rle_len = (uint32_t)(data.len - rle_at);
            unsigned k;
            for (k = 0; k < 4; k++) b[k] = (uint8_t)(rle_len >> (8u * k));
            memcpy(data.buf + count_at, b, 4);
        }
        vec_put(&data, "\0\0\0", 3);     /* frame terminator             */
    }

    total = head.len + data.len;
    if (total > cap) {
        free(head.buf);
        free(data.buf);
        return 0;
    }
    for (i = 0; i < FONT_COUNT; i++) {
        uint32_t p = (uint32_t)(head.len + sheet_off[i]);
        unsigned k;
        for (k = 0; k < 4; k++)
            head.buf[ptr_at + i * 4u + k] = (uint8_t)(p >> (8u * k));
    }
    memcpy(out, head.buf, head.len);
    memcpy(out + head.len, data.buf, data.len);
    free(head.buf);
    free(data.buf);
    return total;
}

/* ---------------- render + evidence ---------------------------------- */

static uint8_t surf_mem[SUR_W * SUR_H];
static uint8_t scratch[SCRATCH_LEN];
static uint32_t row32[SUR_W];
static uint8_t payload[SUR_W * SUR_H * 3];

static int render_dump(const char *outdir, const char *tag, unsigned i,
                       const char *variant, const uint16_t *codes, size_t n,
                       uint8_t miss_policy, const d2r_font_tbl *font,
                       const d2r_dc6 *sheet, const d2r_palette *pal) {
    d2r_surface s;
    d2r_font_raster_opts opts;
    d2r_font_raster_metrics mm;
    uint64_t fnv, rgbfnv;
    char path[512];
    FILE *f;
    uint32_t y;
    int rc;

    s.w = SUR_W;
    s.h = SUR_H;
    s.pitch = SUR_W;
    s.indices = surf_mem;
    memset(surf_mem, SUR_BG, sizeof surf_mem);

    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);
    opts.miss_policy = miss_policy;
    rc = d2r_font_raster_text(&s, sizeof surf_mem, font, sheet, codes, n,
                              PEN_X, PEN_Y, &opts, &mm);
    if (rc != D2R_FONT_RASTER_OK) {
        fprintf(stderr, "harness: render %u/%s failed: %s\n", i, variant,
                d2r_font_raster_errstr(rc));
        return -1;
    }
    fnv = fnv1a64(surf_mem, sizeof surf_mem);

    for (y = 0; y < SUR_H; y++) {
        uint32_t x;
        d2r_palette_apply_row(pal, surf_mem + (size_t)y * SUR_W,
                              row32, SUR_W);
        for (x = 0; x < SUR_W; x++) {
            size_t o = ((size_t)y * SUR_W + x) * 3u;
            payload[o] = d2r_rgba_r(row32[x]);
            payload[o + 1] = d2r_rgba_g(row32[x]);
            payload[o + 2] = d2r_rgba_b(row32[x]);
        }
    }
    rgbfnv = fnv1a64(payload, sizeof payload);

    if (snprintf(path, sizeof path, "%s/%s_%02u_%s.ppm", outdir, tag, i,
                 variant) >= (int)sizeof path)
        return -1;
    f = fopen(path, "wb");
    if (f == NULL) {
        fprintf(stderr, "harness: cannot write %s\n", path);
        return -1;
    }
    fprintf(f, "P6\n%u %u\n255\n", SUR_W, SUR_H);
    fwrite(payload, 1, sizeof payload, f);
    fclose(f);

    printf("ppm\t%u\t%s\t%s_%02u_%s.ppm\t%016llx\t%016llx\t%ld\t%ld\t"
           "%ld\t%ld\n",
           i, variant, tag, i, variant,
           (unsigned long long)fnv, (unsigned long long)rgbfnv,
           mm.cells, mm.misses, mm.width, mm.height);
    return 0;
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
    buf = malloc(sz ? (size_t)sz : 1);
    if (buf == NULL || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = (size_t)sz;
    return buf;
}

int main(int argc, char **argv) {
    const char *outdir, *tblpath, *tag;
    unsigned ns, maxlen, i, selected = 0;
    uint32_t n;
    static uint8_t fontbuf[12u + FONT_COUNT * 14u];
    static uint8_t sheetbuf[65536];
    size_t fontlen, sheetlen;
    static uint8_t canvas[64];
    d2r_font_tbl font;
    d2r_dc6 sheet;
    d2r_palette pal;
    d2r_tbl t;
    uint8_t *data;
    size_t len = 0;
    int rc;

    if (argc != 6) {
        fprintf(stderr, "usage: %s OUTDIR TBLPATH NS MAXLEN TAG\n",
                argv[0]);
        return 2;
    }
    outdir = argv[1];
    tblpath = argv[2];
    ns = (unsigned)atoi(argv[3]);
    maxlen = (unsigned)atoi(argv[4]);
    tag = argv[5];
    if (ns == 0 || maxlen < MIN_LEN || maxlen >= MAX_CODES) return 2;

    /* authored font fixtures (no Blizzard bytes) */
    fontlen = build_font_tbl(fontbuf, sizeof fontbuf);
    sheetlen = build_sheet(sheetbuf, sizeof sheetbuf);
    if (fontlen == 0 || sheetlen == 0) {
        fprintf(stderr, "harness: fixture build failed\n");
        return 2;
    }
    if (d2r_font_tbl_open(&font, fontbuf, fontlen) != D2R_FONT_TBL_OK ||
        d2r_dc6_parse(&sheet, sheetbuf, sheetlen) != D2R_DC6_OK ||
        sheet.frame_count != FONT_COUNT) {
        fprintf(stderr, "harness: fixture open failed\n");
        return 2;
    }

    /* frame-cell evidence: every authored frame decoded through the REAL
     * d2r_dc6_decode_frame must equal its owner code's documented
     * pattern (owner_of(frame_of(s)) == s; 68 == 7^-1 mod 95) */
    for (i = 0; i < FONT_COUNT; i++) {
        uint16_t owner = owner_of(i);
        uint32_t w = frame_w[i], h = frame_h[i];
        long got = d2r_dc6_decode_frame(&sheet, i, canvas,
                                        (size_t)w * h);
        if (got != (long)(w * h)) {
            fprintf(stderr, "harness: frame %u decode %ld != %lu\n", i,
                    got, (unsigned long)(w * h));
            return 2;
        }
        printf("frame\t%u\t%u\t%u\t%u\t%016llx\n", i, (unsigned)owner, w,
               h, (unsigned long long)fnv1a64(canvas, (size_t)w * h));
    }

    for (i = 0; i < 256; i++)
        pal.c[i] = d2r_rgba_pack((uint8_t)i, (uint8_t)i, (uint8_t)i, 255);

    /* REAL string TBL */
    data = slurp(tblpath, &len);
    if (data == NULL) {
        fprintf(stderr, "harness: %s: read failed\n", tblpath);
        return 2;
    }
    rc = d2r_tbl_open(&t, data, len);
    if (rc != D2R_TBL_OK) {
        fprintf(stderr, "harness: %s: %s\n", tblpath, d2r_tbl_errstr(rc));
        return 2;
    }
    printf("tbl\t%u\t%u\n", (unsigned)d2r_tbl_count(&t),
           (unsigned)t.active_count);

    for (n = 0; n < d2r_tbl_count(&t) && selected < ns; n++) {
        uint32_t record = 0, vlen = 0;
        const char *key = NULL, *value = NULL;
        uint16_t codes[MAX_CODES];
        uint16_t missy[MAX_CODES];
        size_t j, k;
        rc = d2r_tbl_at(&t, n, &record, &key, &value, &vlen);
        if (rc != D2R_TBL_OK) continue;      /* inactive record: skip    */
        if (vlen < MIN_LEN || vlen > maxlen) continue;
        for (j = 0; j < vlen; j++)
            if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E)
                break;
        if (j < vlen) continue;              /* non-printable: skip      */

        printf("sel\t%u\t%u\t%u\n", selected, (unsigned)record,
               (unsigned)vlen);

        for (j = 0; j < vlen; j++)
            codes[j] = (uint16_t)(uint8_t)value[j];
        k = vlen / 2;                        /* miss injection point     */
        for (j = 0; j < vlen; j++)
            missy[j] = (j == k) ? (uint16_t)MISS_CODE : codes[j];

        if (render_dump(outdir, tag, selected, "asis", codes, vlen,
                        D2R_FONT_RASTER_MISS_SKIP, &font, &sheet,
                        &pal) != 0)
            return 2;
        if (render_dump(outdir, tag, selected, "skip", missy, vlen,
                        D2R_FONT_RASTER_MISS_SKIP, &font, &sheet,
                        &pal) != 0)
            return 2;
        if (render_dump(outdir, tag, selected, "stop", missy, vlen,
                        D2R_FONT_RASTER_MISS_STOP, &font, &sheet,
                        &pal) != 0)
            return 2;
        selected++;
    }
    printf("done\t%u\n", selected);
    free(data);
    d2r_dc6_free(&sheet);
    return 0;
}
"""


# ------------------------------------------------------------------------ #
# Harness build + drive                                                    #
# ------------------------------------------------------------------------ #

RUNTIME_SRCS = ["tbl", "font_tbl", "dc6", "font_raster", "raster",
                "palette", "address_space"]


def make_run_dir() -> Path:
    d = OUTBASE / ("run-%s-%s" % (datetime.now().strftime("%Y%m%d-%H%M%S"),
                                  uuid.uuid4().hex[:8]))
    d.mkdir(parents=True, exist_ok=False)
    return d


def compile_harness(run_dir: Path, cc: str) -> Path:
    exe = run_dir / ("menu_text_harness_" + cc)
    cmd = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
           "-pedantic", "-I", str(REPO / "runtime/include"),
           "-o", str(exe), str(run_dir / "menu_text_harness.c")]
    cmd += [str(REPO / "runtime/src" / (m + ".c")) for m in RUNTIME_SRCS]
    subprocess.run(cmd, check=True, capture_output=True, text=True)
    return exe


def parse_tsv(text: str) -> dict:
    out = {"tbl": {}, "frames": {}, "sel": [], "ppm": [], "done": None}
    for line in text.splitlines():
        f = line.split("\t")
        if f[0] == "tbl":
            out["tbl"] = {"count": int(f[1]), "active": int(f[2])}
        elif f[0] == "frame":
            out["frames"][int(f[1])] = {"code": int(f[2]), "w": int(f[3]),
                                        "h": int(f[4]), "fnv": int(f[5], 16)}
        elif f[0] == "sel":
            out["sel"].append({"i": int(f[1]), "record": int(f[2]),
                               "vlen": int(f[3])})
        elif f[0] == "ppm":
            out["ppm"].append({"i": int(f[1]), "variant": f[2],
                               "file": f[3], "fnv": int(f[4], 16),
                               "rgbfnv": int(f[5], 16),
                               "cells": int(f[6]), "misses": int(f[7]),
                               "width": int(f[8]), "height": int(f[9])})
        elif f[0] == "done":
            out["done"] = int(f[1])
    return out


def run_harness(exe: Path, outdir: Path, tbl: Path, ns: int, maxlen: int,
                tag: str) -> dict:
    outdir.mkdir(parents=True, exist_ok=True)
    proc = subprocess.run([str(exe), str(outdir), str(tbl), str(ns),
                           str(maxlen), tag],
                          capture_output=True, text=True)
    if proc.returncode != 0:
        raise AssertionError("harness %s failed (%d): %s"
                             % (tag, proc.returncode, proc.stderr[-500:]))
    return parse_tsv(proc.stdout)


# ------------------------------------------------------------------------ #
# Unit tests: the truth model itself (always run, no staging needed)       #
# ------------------------------------------------------------------------ #

class TruthModelTest(unittest.TestCase):
    def test_fnv1a64_vectors(self):
        self.assertEqual(fnv1a64(b""), 0xCBF29CE484222325)
        self.assertEqual(fnv1a64(b"a"), 0xAF63DC4C8601EC8C)
        self.assertEqual(fnv1a64(b"foobar"), 0x85944171F73967E8)

    def test_glyph_formulas_match_documentation(self):
        # spot vectors of the documented formulas (MENU_TEXT_E2E.md)
        self.assertEqual(glyph_metrics(0x20), (3, 7))
        self.assertEqual(glyph_metrics(0x23), (6, 7))
        self.assertEqual(glyph_metrics(0x41), (4, 7))
        self.assertEqual(glyph_metrics(0x7E), (5, 8))
        self.assertEqual(frame_of(0), 0)
        self.assertEqual(frame_of(1), 7)
        self.assertEqual(frame_of(94), 88)
        self.assertEqual(sorted(frame_of(i) for i in range(FONT_COUNT)),
                         list(range(FONT_COUNT)))  # bijection
        for s in range(FONT_COUNT):
            self.assertEqual(owner_slot(frame_of(s)), s)  # inverse holds
        self.assertEqual(owner_slot(7), 1)
        for code in range(FONT_LO, FONT_LO + FONT_COUNT):
            w, h = glyph_metrics(code)
            for x in range(w):
                for y in range(h):
                    p = frame_pixel(code, x, y)
                    if code == 0x20:
                        self.assertEqual(p, 0)  # space: fully transparent
                    else:
                        self.assertTrue(0x20 <= p <= 0xFE)
                        self.assertNotEqual(p, SUR_BG)  # no BG collisions

    def test_compose_hand_derived_a(self):
        # 'A' = 0x41: 4x7 frame; idx = 0x20 + (455 + 3x + 11y) % 223;
        # 455 % 223 = 9 and 9 + 3x + 11y <= 86 < 223, so no wrap:
        # idx = 0x29 + 3x + 11y.  Hand-derived rows at (8, 8) over 0x0A:
        rows = [[0x29 + 11 * y + 3 * x for x in range(4)]
                for y in range(7)]
        surf, cells, width, height = compose([0x41])
        self.assertEqual((cells, width, height), (1, 4, 7))
        for y, row in enumerate(rows):
            for x, want in enumerate(row):
                self.assertEqual(surf[(8 + y) * SUR_W + (8 + x)], want,
                                 "glyph cell (%d,%d)" % (x, y))
        # everything outside the 4x7 cell stays untouched background
        others = [(xx, yy) for yy in range(SUR_H) for xx in range(SUR_W)
                  if not (8 <= xx < 12 and 8 <= yy < 15)]
        self.assertTrue(all(surf[yy * SUR_W + xx] == SUR_BG
                            for xx, yy in others))

    def test_compose_advances_by_record_width_and_skips_transparent(self):
        # pen advances by record width (4 for 'A'); the transparent space
        # glyph (0x20) draws nothing but still advances 3
        s1, c1, w1, h1 = compose([0x41, 0x41])
        s2, c2, w2, h2 = compose([0x41, 0x20, 0x41])
        self.assertEqual((c1, w1, h1), (2, 8, 7))
        self.assertEqual((c2, w2, h2), (3, 11, 7))
        # 'A' no.2 in s2 sits 3 px right of 'A' no.2 in s1
        for y in range(7):
            for x in range(4):
                a = s1[(8 + y) * SUR_W + (12 + x)]
                b = s2[(8 + y) * SUR_W + (15 + x)]
                self.assertEqual(a, b)

    def test_mini_reader_and_selection_on_synthetic_tbl(self):
        data = build_synthetic_tbl([("k0", "Four!"), ("k1", "x"),
                                    ("k2", "This is 12"),
                                    ("k3", "non-ascii \x7f here"),
                                    ("k4", "Last1")])
        rows = list(iter_records(data))
        self.assertEqual([r[0] for r in rows], [0, 1, 2, 3, 4])
        self.assertEqual([r[1] for r in rows], [0, 1, 2, 3, 4])
        self.assertEqual(rows[2][2], b"This is 12")
        # selection: len 4..28 printable ASCII only, iteration order
        sel = select_strings(data, 10)
        self.assertEqual([r[0] for r in sel], [0, 2, 4])
        self.assertEqual([r[1] for r in sel],
                         [b"Four!", b"This is 12", b"Last1"])
        # ns cap honored
        self.assertEqual(len(select_strings(data, 2)), 2)

    def test_mini_reader_skips_inactive_records(self):
        data = build_synthetic_tbl([("a", "Four!"), ("b", "Five5"),
                                    ("c", "Sixxx6")], inactive={1})
        rows = list(iter_records(data))
        self.assertIsNone(rows[1][1])
        self.assertIsNone(rows[1][2])
        self.assertEqual([r[0] for r in select_strings(data, 10)],
                         [0, 2])


# ------------------------------------------------------------------------ #
# Real-tier tests (SKIP when the read-only staging is absent)              #
# ------------------------------------------------------------------------ #

def staging_tables():
    found = []
    for tag, fname, pinned in TABLES:
        p = STAGING / fname
        if not p.exists():
            return None
        found.append((tag, p, pinned))
    return found


@unittest.skipUnless(staging_tables() is not None and
                     shutil.which("gcc") is not None,
                     "real TBL staging absent (explicit extraction not "
                     "run): see docs/fleet/TBL_REAL_VERIFY.md")
class RealMenuTextTest(unittest.TestCase):
    NS, MAXLEN = N_STRINGS, MAX_LEN

    @classmethod
    def setUpClass(cls):
        cls.run_dir = make_run_dir()
        (cls.run_dir / "menu_text_harness.c").write_text(HARNESS_C)
        cls.exes = {}
        for cc in ("gcc", "clang"):
            if shutil.which(cc) is None:
                continue
            cls.exes[cc] = compile_harness(cls.run_dir, cc)
        cls.tables = staging_tables()
        # results[tag][cc] and results[tag]["rerun"] (gcc second run)
        cls.results = {}
        for tag, path, _pinned in cls.tables:
            cls.results[tag] = {"path": path}
            cls.results[tag]["gcc"] = run_harness(
                cls.exes["gcc"], cls.run_dir / ("out_gcc_" + tag),
                path, cls.NS, cls.MAXLEN, tag)
            cls.results[tag]["rerun"] = run_harness(
                cls.exes["gcc"], cls.run_dir / ("out_gcc2_" + tag),
                path, cls.NS, cls.MAXLEN, tag)
            if "clang" in cls.exes:
                cls.results[tag]["clang"] = run_harness(
                    cls.exes["clang"], cls.run_dir / ("out_clang_" + tag),
                    path, cls.NS, cls.MAXLEN, tag)
            with open(path, "rb") as f:
                cls.results[tag]["data"] = f.read()

    # -- selection: tbl.c iteration over the REAL table -------------------

    def test_01_selection_matches_python_iteration(self):
        for tag, _path, pinned in self.tables:
            res = self.results[tag]
            py = select_strings(res["data"], self.NS)
            self.assertEqual(res["gcc"]["done"], self.NS)
            self.assertEqual(len(res["gcc"]["sel"]), self.NS)
            for k, row in enumerate(res["gcc"]["sel"]):
                self.assertEqual(row["i"], k)
                self.assertEqual(row["record"], py[k][0],
                                 "%s sel %d record" % (tag, k))
                self.assertEqual(row["vlen"], len(py[k][1]),
                                 "%s sel %d vlen" % (tag, k))
            if pinned is not None:
                self.assertEqual(res["gcc"]["tbl"]["count"], pinned)

    def test_02_frames_decode_to_pattern(self):
        for tag in self.results:
            frames = self.results[tag]["gcc"]["frames"]
            self.assertEqual(len(frames), FONT_COUNT)
            for f in range(FONT_COUNT):
                owner = FONT_LO + owner_slot(f)
                w, h = glyph_metrics(owner)
                fr = frames[f]
                self.assertEqual(fr["code"], owner)
                self.assertEqual((fr["w"], fr["h"]), (w, h))
                self.assertEqual(fr["fnv"], fnv1a64(frame_bytes(owner)),
                                 "%s frame %d" % (tag, f))

    # -- the end-to-end render: cell-exact vs compose truth ---------------

    def _variant_expect(self, val: bytes, variant: str):
        s = [b for b in val]
        k = len(s) // 2
        if variant == "asis":
            codes, miss_at = s, False
        else:
            codes = s[:k] + [MISS_CODE] + s[k:]
            miss_at = True
        if variant == "asis":
            truth_codes = s
        elif variant == "skip":      # MISS_SKIP: miss advances 0, delete it
            truth_codes = s[:k] + s[k + 1:]
        else:                        # MISS_STOP: string ends at the miss
            truth_codes = s[:k]
        surf, cells, width, height = compose(truth_codes)
        return surf, cells, width, height, miss_at

    def test_03_render_cell_exact_ppm_and_fnv(self):
        for tag, _path, _pinned in self.tables:
            res = self.results[tag]
            py = select_strings(res["data"], self.NS)
            by_key = {(p["i"], p["variant"]): p for p in res["gcc"]["ppm"]}
            for i, (_record, val) in enumerate(py):
                for variant in ("asis", "skip", "stop"):
                    row = by_key[(i, variant)]
                    surf, cells, width, height, miss_at = \
                        self._variant_expect(val, variant)
                    msg = "%s #%d %s" % (tag, i, variant)
                    self.assertEqual(row["fnv"],
                                     fnv1a64(bytes(surf)), msg + " fnv")
                    self.assertEqual(
                        row["rgbfnv"],
                        fnv1a64(bytes(b for i in surf for b in (i, i, i))),
                        msg + " rgbfnv")
                    self.assertEqual(row["cells"], cells, msg + " cells")
                    self.assertEqual(row["width"], width, msg + " width")
                    self.assertEqual(row["height"], height,
                                     msg + " height")
                    self.assertEqual(row["misses"], 1 if miss_at else 0,
                                     msg + " misses")
                    # the PPM artifact itself must be the exact recomposition
                    ppm = (self.run_dir / ("out_gcc_" + tag) /
                           row["file"]).read_bytes()
                    self.assertEqual(ppm, ppm_bytes(surf), msg + " ppm")

    def test_04_miss_semantics_skip_and_stop(self):
        # Documented fallback proof: 0x7F has no font record.  SKIP keeps
        # rendering after the miss (pixels == miss deleted); STOP ends the
        # string there (pixels == prefix only).
        for tag, _path, _pinned in self.tables:
            res = self.results[tag]
            py = select_strings(res["data"], self.NS)
            by_key = {(p["i"], p["variant"]): p for p in res["gcc"]["ppm"]}
            for i, (_record, val) in enumerate(py):
                asis = by_key[(i, "asis")]
                skip = by_key[(i, "skip")]
                stop = by_key[(i, "stop")]
                k = len(val) // 2
                self.assertEqual(asis["misses"], 0)
                self.assertEqual(asis["cells"], len(val))
                # SKIP: everything except the miss advances; pixels equal
                # the miss-deleted asis composition, width loses one glyph
                self.assertEqual(skip["misses"], 1)
                self.assertEqual(skip["cells"], len(val) - 1)
                del_surf, del_cells, del_w, del_h = compose(
                    list(val[:k]) + list(val[k + 1:]))
                self.assertEqual(skip["fnv"], fnv1a64(bytes(del_surf)))
                self.assertEqual(skip["width"], del_w)
                self.assertEqual(skip["height"], del_h)
                self.assertEqual(skip["cells"], del_cells)
                # STOP: only the k-char prefix is drawn
                pre_surf, pre_cells, pre_w, pre_h = compose(list(val[:k]))
                self.assertEqual(stop["misses"], 1)
                self.assertEqual(stop["cells"], pre_cells)
                self.assertEqual(stop["width"], pre_w)
                self.assertEqual(stop["height"], pre_h)
                self.assertEqual(stop["fnv"], fnv1a64(bytes(pre_surf)))

    # -- determinism: reruns + both compilers ------------------------------

    @staticmethod
    def _volatile_free(res: dict) -> list:
        return [[p["i"], p["variant"], p["fnv"], p["rgbfnv"], p["cells"],
                 p["misses"], p["width"], p["height"]]
                for p in res["ppm"]]

    def test_05_stable_across_reruns_and_compilers(self):
        for tag, _path, _pinned in self.tables:
            res = self.results[tag]
            r1, r2 = res["gcc"], res["rerun"]
            self.assertEqual(r1["sel"], r2["sel"])
            self.assertEqual(r1["frames"], r2["frames"])
            self.assertEqual(self._volatile_free(r1),
                             self._volatile_free(r2))
            if "clang" not in res:
                continue
            rc = res["clang"]
            self.assertEqual(r1["sel"], rc["sel"])
            self.assertEqual(r1["frames"], rc["frames"])
            self.assertEqual(self._volatile_free(r1),
                             self._volatile_free(rc))
            # PPM artifacts byte-identical across compilers too
            for p1 in r1["ppm"]:
                a = (self.run_dir / ("out_gcc_" + tag) /
                     p1["file"]).read_bytes()
                b = (self.run_dir / ("out_clang_" + tag) /
                     p1["file"]).read_bytes()
                self.assertEqual(a, b, "%s %s" % (tag, p1["file"]))

    @classmethod
    def tearDownClass(cls):
        # keep a small plain-text evidence summary under build/ (no game
        # bytes: record numbers, lengths, hashes only)
        lines = ["# glm2-menu-text-e2e evidence summary", ""]
        for tag, path, _pinned in cls.tables:
            res = cls.results[tag]
            lines.append("table %s (%s)" % (tag, path.name))
            lines.append("  count=%d active=%d selected=%d"
                         % (res["gcc"]["tbl"]["count"],
                            res["gcc"]["tbl"]["active"],
                            res["gcc"]["done"]))
            for row in res["gcc"]["sel"]:
                lines.append("  sel i=%d record=%d vlen=%d"
                             % (row["i"], row["record"], row["vlen"]))
            for p in res["gcc"]["ppm"]:
                lines.append("  ppm i=%d %s fnv=%016x rgbfnv=%016x "
                             "cells=%d misses=%d w=%d h=%d"
                             % (p["i"], p["variant"], p["fnv"],
                                p["rgbfnv"], p["cells"], p["misses"],
                                p["width"], p["height"]))
            lines.append("")
        (cls.run_dir / "evidence.txt").write_text("\n".join(lines) + "\n")
        print("menu-text e2e: artifacts in %s" % cls.run_dir)


if __name__ == "__main__":
    unittest.main(verbosity=2)
