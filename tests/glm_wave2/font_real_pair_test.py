#!/usr/bin/env python3
"""REAL font-pair verification: data\\local\\font\\latin font .tbl + .DC6
through font_tbl.c + dc6.c + font_raster.c + the user32 text adapters
(wave 44 glm2-font-real-pair).

Upgrades the font tier from AUTHORED to REAL: the four latin menu fonts
(font16/24/30/42 — .TBL glyph tables plus their matching .DC6 glyph
sheets) are extracted from d2data.mpq by an EXPLICIT, budget-capped
command (see docs/fleet/FONT_REAL_PAIR.md; gitignored staging under
build/glm2-font-real-pair/run-001/font, READ-ONLY).  The suite never
extracts: it is SKIP (never FAIL) when the staging is absent.

Layers:

  1. Truth model (pure stdlib, always run): an independent mini font-TBL
     reader (documented 12-byte header + 14-byte glyph records, mirroring
     runtime/include/d2r/font_tbl.h) and an independent mini DC6 frame
     decoder (documented pointer-table + RLE layout, mirroring
     runtime/include/d2r/dc6.h), plus a compose() that renders a string
     the way font_raster documents it (top-aligned whole frames, advance
     = record width, index 0 transparent).  Unit tests exercise both on
     tiny synthetic fixtures BUILT here (no Blizzard bytes), including
     bottom-up and flipped orientations and transparent runs.
  2. Real tier (SKIP when staging absent): a generated C harness (unique
     per-run dir under build/glm2-font-real-pair/, NOT tracked) drives
     the REAL decoders over the REAL pairs and prints token-keyed TSV
     carrying NO game bytes (counts, metrics, FNV-1a-64 hashes only):
       - PAIR invariants: every glyph record's frame index resolves
         within the DC6 frame count; code==record==frame (stock Latin
         identity, asserted because it holds, never relied on by the
         decoders); present==1; record height == header height byte;
         sheet cell uniform; lookup()==at() agreement.
       - EVERY sheet frame decoded through d2r_dc6_decode_frame with a
         running FNV compared against the Python mini-decoder.
       - the sample string rendered through d2r_font_raster_text onto an
         authored surface: metrics + surface FNV + rgb FNV + PPM, all
         equal to the Python compose truth byte-for-byte.
       - the SAME pair through the user32 text adapters: native
         d2r_user32_text_out, guest-shaped TextOutA over a real d2r
         arena, and guest DrawTextA (DT_TOP|DT_LEFT in a containing
         rect) — all three must be FNV-identical to the font_raster
         render; extent == measured metrics; DrawTextA returns the
         header line advance.
  3. Determinism: FNVs/TSV rows stable across reruns and gcc/clang;
     PPMs byte-identical across compilers.  A small regression dict pins
     the run-001 headline (counts, cells, frame/render FNVs) so drift
     fails loudly; update it only via the documented re-extraction.

Honesty: the glyph SHAPES are the game's own art — this tier claims
STRUCTURAL PAIRING + DETERMINISM, not artistic correctness (a render-lane
pixel comparison remains future work).  On real files the record width
byte is the ADVANCE and does NOT equal the frame's ink width (sheets ship
one uniform cell per size); the frame is the truth for pixels, exactly as
font_raster.h documents.

Run:  python3 tests/glm_wave2/font_real_pair_test.py [-v]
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
    "FONT_REAL_PAIR_STAGING",
    str(REPO / "build/glm2-font-real-pair/run-001/font")))
OUTBASE = REPO / "build/glm2-font-real-pair"

REL = "data/local/font/latin"
# (name, pinned header height, pinned sheet cell) — run-001 facts.
FONTS = [
    ("font16", 10, (14, 16)),
    ("font24", 15, (22, 26)),
    ("font30", 19, (29, 30)),
    ("font42", 27, (39, 41)),
]
SAMPLE = "SINGLE PLAYER"

# Shared constants with the generated harness (kept literally in sync).
SUR_W, SUR_H, SUR_BG = 320, 64, 0x0A
PEN_X, PEN_Y = 8, 8

# run-001 regression pins (docs/fleet/FONT_REAL_PAIR.md): frame-decode
# and sample-render FNV-1a-64 per font.  Present only to fail loudly if
# evidence drifts from the documented run.
PINS = {
    "font16": ("6bf39c0a0a9010ff", "d523ba36b58c6048"),
    "font24": ("0a4dc08e9faf646c", "98871fa33ca21a00"),
    "font30": ("4bf11c191b5e0409", "6280d4dbc9fc6f77"),
    "font42": ("8b06d1bf41843758", "0099301211bb8566"),
}


# ------------------------------------------------------------------------ #
# Truth model (independent mini-readers; documented layouts only)          #
# ------------------------------------------------------------------------ #

def fnv1a64(data: bytes, h: int = 0xCBF29CE484222325) -> int:
    """FNV-1a, 64-bit (the evidence hash on both sides); chainable."""
    for b in data:
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def read_font_tbl(data: bytes):
    """Mini font .tbl reader: (header dict, [glyph dict per record])."""
    if data[:5] != b"Woo!\x01":
        raise ValueError("bad signature")
    version, locale = struct.unpack_from("<HI", data, 4)
    hdr = {"version": version, "locale": locale,
           "height": data[10], "width": data[11]}
    recs = []
    for i in range((len(data) - 12) // 14):
        r = data[12 + 14 * i:12 + 14 * i + 14]
        recs.append({"code": struct.unpack_from("<H", r, 0)[0],
                     "width": r[3], "height": r[4], "present": r[5],
                     "frame": struct.unpack_from("<H", r, 8)[0]})
    return hdr, recs


def decode_dc6(data: bytes):
    """Mini DC6 frame decoder: [(w, h, row-major pixel bytes)] in frame
    order (direction-major, pointers honored).  Index 0 pixels are the
    transparent value."""
    dirs = struct.unpack_from("<i", data, 16)[0]
    fpd = struct.unpack_from("<i", data, 20)[0]
    ptrs = struct.unpack_from("<%dI" % (dirs * fpd), data, 24)
    frames = []
    for p in ptrs:
        flipped, w, h = struct.unpack_from("<III", data, p)
        length, = struct.unpack_from("<I", data, p + 28)
        rle = data[p + 32:p + 32 + length]
        px = bytearray(w * h)
        row = h - 1 if not flipped else 0
        pos = x = 0
        for _ in range(h):
            while True:
                b = rle[pos]
                pos += 1
                if b == 0x80:                    # end of line
                    break
                if b & 0x80:                     # transparent run
                    x += b & 0x7F
                else:                            # opaque run
                    px[row * w + x:row * w + x + b] = rle[pos:pos + b]
                    pos += b
                    x += b
            row = row - 1 if not flipped else row + 1
            x = 0
        frames.append((w, h, bytes(px)))
    return frames


def compose(recs, frames, codes, sur_w=SUR_W, sur_h=SUR_H, bg=SUR_BG,
            pen_x=PEN_X, pen_y=PEN_Y):
    """font_raster contract by hand: top-aligned whole frames at the pen,
    advance = record width, index 0 transparent, raster-clip to the
    surface.  Returns (surface bytearray, cells, width, height)."""
    surf = bytearray([bg]) * (sur_w * sur_h)
    pen, cells, width, height = pen_x, 0, 0, 0
    for c in codes:
        g = recs[c]
        w, h, px = frames[g["frame"]]
        for yy in range(h):
            for xx in range(w):
                idx = px[yy * w + xx]
                if idx == 0:
                    continue
                X, Y = pen + xx, pen_y + yy
                if 0 <= X < sur_w and 0 <= Y < sur_h:
                    surf[Y * sur_w + X] = idx
        pen += g["width"]
        width += g["width"]
        cells += 1
        height = max(height, h)
    return surf, cells, width, height


def ppm_bytes(surf) -> bytes:
    """Grayscale-identity palette (index -> r=g=b=index) P6 PPM."""
    payload = bytes(b for i in surf for b in (i, i, i))
    return b"P6\n%d %d\n255\n" % (SUR_W, SUR_H) + payload


def frames_fnv(frames) -> int:
    """Running FNV over every frame's pixels in frame order."""
    h = 0xCBF29CE484222325
    for _w, _h, px in frames:
        h = fnv1a64(px, h)
    return h


# ---------------- synthetic (authored) fixture builders ----------------- #

def build_font_tbl(records, version=1, locale=0x01000000,
                   height=10, width=20) -> bytes:
    """records: (code, w, h, present, frame) tuples, documented layout.
    The signature is "Woo!" + the version u16 (byte 4 is its low byte,
    0x01 for every shipped table — font_tbl.h's "Woo!\\x01")."""
    out = bytearray(b"Woo!" + struct.pack("<HIBB", version, locale,
                                          height, width))
    for code, w, h, p, f in records:
        out += struct.pack("<HBBBBHHI", code, 0, w, h, p, 0, f, 0)
    return bytes(out)


def rle_row(row: bytes) -> bytes:
    """One scanline as stored in a DC6 (runs + 0x80 terminator)."""
    out = bytearray()
    x = 0
    while x < len(row):
        run = 1
        while x + run < len(row) and run < 127 and \
                (row[x] == 0) == (row[x + run] == 0):
            run += 1
        if row[x] == 0:
            out.append(0x80 | run)
        else:
            out.append(run)
            out += row[x:x + run]
        x += run
    out.append(0x80)
    return bytes(out)


def build_dc6(frames) -> bytes:
    """frames: (w, h, row-major pixels, flipped) -> minimal DC6 bytes."""
    head = bytearray(struct.pack("<iiIIii", 6, 1, 1, 0, 1, len(frames)))
    ptr_at = len(head)
    head += b"\0" * (4 * len(frames))
    body = bytearray()
    offs = []
    for w, h, px, flipped in frames:
        offs.append(len(body))
        rle = bytearray()
        order = range(h) if flipped else range(h - 1, -1, -1)
        for y in order:
            rle += rle_row(px[y * w:(y + 1) * w])
        body += struct.pack("<IIIIIIII", flipped, w, h, 0, 0, 0, 0,
                            len(rle)) + rle + b"\0\0\0"
    for i, off in enumerate(offs):
        struct.pack_into("<I", head, ptr_at + 4 * i, len(head) + off)
    return bytes(head + body)


# ------------------------------------------------------------------------ #
# The generated C harness (NOT tracked; built into the per-run dir)        #
# ------------------------------------------------------------------------ #

HARNESS_C = r"""
/* font_pair_harness.c — generated by
 * tests/glm_wave2/font_real_pair_test.py (wave 44 glm2-font-real-pair).
 * NOT tracked; lives (with all PPM evidence) under build/.
 *
 * Drives the REAL text stack over REAL font pairs from d2data.mpq:
 * font_tbl (pair scan) -> dc6 (every frame decoded) -> font_raster
 * (sample render) -> user32 text adapters (native + guest TextOutA,
 * guest DrawTextA).  Stdout carries NO game bytes: counts, metrics and
 * FNV-1a-64 hashes only.  TSV rows (TAB-separated, first token keyed):
 *   tbl<T>i<T>name<T>len<T>version<T>locale<T>hdrH<T>hdrW<T>glyphs
 *   dc6<T>i<T>name<T>dirs<T>fpd<T>frames
 *   pair<T>i<T>name<T>bad_at<T>code_mm<T>frame_mm<T>not_present<T>
 *       frame_oor<T>h_mm<T>lookup_mm
 *   cell<T>i<T>name<T>cellw<T>cellh          (0/0 = non-uniform)
 *   frames<T>i<T>name<T>decoded<T>fnv
 *   render<T>i<T>name<T>cells<T>misses<T>w<T>h<T>fnv<T>rgbfnv<T>ppm
 *   extent<T>i<T>name<T>cx<T>cy
 *   natout<T>i<T>name<T>fnv<T>width
 *   guestout<T>i<T>name<T>fnv<T>rc
 *   drawtext<T>i<T>name<T>rc<T>fnv
 *   done<T>fonts
 *
 * Usage: font_pair_harness OUTDIR FONTDIR
 */
#include "d2r/dc6.h"
#include "d2r/font_raster.h"
#include "d2r/font_tbl.h"
#include "d2r/raster.h"
#include "d2r/user32_text_adapters.h"
#include "d2r/video_driver.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SUR_W      320u
#define SUR_H      64u
#define SUR_BG     0x0A
#define PEN_X      8
#define PEN_Y      8
#define NFONTS     4u
#define SAMPLE     "SINGLE PLAYER"
#define HDC_BASE   0x00020000u
#define ARENA      0x00100000u
#define A_STR      0x00010000u
#define A_RECT     0x00010100u
#define SCRATCH_CAP 8192u

static uint8_t surf1_mem[SUR_W * SUR_H];
static uint8_t surf2_mem[SUR_W * SUR_H];
static uint8_t scratch[SCRATCH_CAP];
static uint32_t row32[SUR_W];
static uint8_t payload[SUR_W * SUR_H * 3];

static uint64_t fnv1a64(const uint8_t *p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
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

static void fill_bg(uint8_t *mem) { memset(mem, SUR_BG, SUR_W * SUR_H); }

/* Grayscale-identity PPM + index/rgb FNV evidence. `name` carries the
 * full file name (including the .ppm extension). */
static void dump_ppm(const char *outdir, const char *name,
                     const uint8_t *mem, const d2r_palette *pal,
                     uint64_t *fnv, uint64_t *rgbfnv) {
    char path[512];
    FILE *f;
    uint32_t x, y;
    for (y = 0; y < SUR_H; y++) {
        d2r_palette_apply_row(pal, mem + (size_t)y * SUR_W, row32, SUR_W);
        for (x = 0; x < SUR_W; x++) {
            size_t o = ((size_t)y * SUR_W + x) * 3u;
            payload[o] = d2r_rgba_r(row32[x]);
            payload[o + 1] = d2r_rgba_g(row32[x]);
            payload[o + 2] = d2r_rgba_b(row32[x]);
        }
    }
    *fnv = fnv1a64(mem, SUR_W * SUR_H);
    *rgbfnv = fnv1a64(payload, sizeof payload);
    if (snprintf(path, sizeof path, "%s/%s", outdir, name) >=
        (int)sizeof path)
        return;
    f = fopen(path, "wb");
    if (f == NULL) return;
    fprintf(f, "P6\n%u %u\n255\n", SUR_W, SUR_H);
    fwrite(payload, 1, sizeof payload, f);
    fclose(f);
}

int main(int argc, char **argv) {
    const char *outdir, *fontdir;
    static const char *const names[NFONTS] = {
        "font16", "font24", "font30", "font42"
    };
    d2r_palette pal;
    d2r_memory *mem;
    unsigned fi;
    uint32_t i;

    if (argc != 3) {
        fprintf(stderr, "usage: %s OUTDIR FONTDIR\n", argv[0]);
        return 2;
    }
    outdir = argv[1];
    fontdir = argv[2];

    for (i = 0; i < 256; i++)
        pal.c[i] = d2r_rgba_pack((uint8_t)i, (uint8_t)i, (uint8_t)i, 255);

    mem = d2r_mem_create(ARENA);
    if (mem == NULL) {
        fprintf(stderr, "harness: no arena\n");
        return 2;
    }

    for (fi = 0; fi < NFONTS; fi++) {
        char path[512], ppm[64];
        uint8_t *tbuf, *dbuf;
        size_t tlen, dlen;
        d2r_font_tbl font;
        d2r_dc6 sheet;
        int rc;
        unsigned code_mm = 0, frame_mm = 0, not_present = 0, frame_oor = 0;
        unsigned h_mm = 0, lookup_mm = 0, bad_at = 0;
        uint32_t cellw = 0, cellh = 0, decoded = 0;
        uint64_t frames_hash = 0xcbf29ce484222325ull;
        uint16_t codes[64];
        size_t ncodes = 0;
        d2r_font_raster_metrics m, m2;
        d2r_font_raster_opts opts;
        d2r_surface s1, s2;
        d2r_user32_text_ctx ctx;
        int32_t cx = -1, cy = -1;
        uint64_t fnv, rgbfnv;
        const char *s = SAMPLE;

        if (snprintf(path, sizeof path, "%s/data/local/font/latin/%s.tbl",
                     fontdir, names[fi]) >= (int)sizeof path)
            return 2;
        tbuf = slurp(path, &tlen);
        if (snprintf(path, sizeof path, "%s/data/local/font/latin/%s.DC6",
                     fontdir, names[fi]) >= (int)sizeof path)
            return 2;
        dbuf = slurp(path, &dlen);
        if (tbuf == NULL || dbuf == NULL) {
            fprintf(stderr, "harness: %s: read failed\n", names[fi]);
            return 2;
        }
        rc = d2r_font_tbl_open(&font, tbuf, tlen);
        if (rc != D2R_FONT_TBL_OK) {
            fprintf(stderr, "harness: %s.tbl: %s\n", names[fi],
                    d2r_font_tbl_errstr(rc));
            return 2;
        }
        rc = d2r_dc6_parse(&sheet, dbuf, dlen);
        if (rc != D2R_DC6_OK) {
            fprintf(stderr, "harness: %s.DC6: %s\n", names[fi],
                    d2r_dc6_errstr(rc));
            return 2;
        }
        printf("tbl\t%u\t%s\t%zu\t%u\t%u\t%u\t%u\t%u\n", fi, names[fi],
               tlen, (unsigned)font.version, (unsigned)font.locale,
               (unsigned)font.height, (unsigned)font.width,
               (unsigned)font.glyph_count);
        printf("dc6\t%u\t%s\t%u\t%u\t%u\n", fi, names[fi],
               (unsigned)sheet.directions,
               (unsigned)sheet.frames_per_direction,
               (unsigned)sheet.frame_count);

        /* ---- PAIR scan: every record vs the sheet -------------------- */
        for (i = 0; i < font.glyph_count; i++) {
            d2r_font_glyph g, gl;
            if (d2r_font_tbl_at(&font, i, &g) != D2R_FONT_TBL_OK) {
                bad_at++;
                continue;
            }
            if (g.code != i) code_mm++;
            if (g.frame != i) frame_mm++;
            if (g.present != 1) not_present++;
            if (g.frame >= sheet.frame_count) frame_oor++;
            if (g.height != font.height) h_mm++;
            if (d2r_font_tbl_lookup(&font, (uint16_t)i, &gl) !=
                    D2R_FONT_TBL_OK ||
                gl.code != g.code || gl.width != g.width ||
                gl.height != g.height || gl.present != g.present ||
                gl.frame != g.frame)
                lookup_mm++;
        }
        /* sheet cell uniformity */
        for (i = 0; i < sheet.frame_count; i++) {
            if (i == 0) {
                cellw = sheet.frames[0].width;
                cellh = sheet.frames[0].height;
            } else if (sheet.frames[i].width != cellw ||
                       sheet.frames[i].height != cellh) {
                cellw = cellh = 0;
                break;
            }
        }
        printf("pair\t%u\t%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n", fi, names[fi],
               bad_at, code_mm, frame_mm, not_present, frame_oor, h_mm,
               lookup_mm);
        printf("cell\t%u\t%s\t%u\t%u\n", fi, names[fi], cellw, cellh);

        /* ---- decode EVERY frame (real pixels, running FNV) ---------- */
        {
            static uint8_t canvas[64 * 1024];
            for (i = 0; i < sheet.frame_count; i++) {
                long got = d2r_dc6_decode_frame(&sheet, i, canvas,
                                                (size_t)cellw * cellh);
                if (got != (long)((size_t)cellw * cellh)) {
                    fprintf(stderr, "harness: %s frame %u decode %ld\n",
                            names[fi], i, got);
                    return 2;
                }
                decoded++;
                {
                    size_t n = (size_t)cellw * cellh, k;
                    for (k = 0; k < n; k++) {
                        frames_hash ^= canvas[k];
                        frames_hash *= 0x100000001b3ull;
                    }
                }
            }
        }
        printf("frames\t%u\t%s\t%u\t%016llx\n", fi, names[fi], decoded,
               (unsigned long long)frames_hash);

        /* ---- render the sample through font_raster ------------------ */
        while (*s) codes[ncodes++] = (uint16_t)(uint8_t)*s++;
        if (d2r_font_raster_measure(&font, &sheet, codes, ncodes, NULL,
                                    &m) != D2R_FONT_RASTER_OK)
            return 2;
        d2r_font_raster_opts_init(&opts, scratch, m.scratch_bytes);
        s1.w = SUR_W; s1.h = SUR_H; s1.pitch = SUR_W;
        s1.indices = surf1_mem;
        fill_bg(surf1_mem);
        if (d2r_font_raster_text(&s1, sizeof surf1_mem, &font, &sheet,
                                 codes, ncodes, PEN_X, PEN_Y, &opts,
                                 &m2) != D2R_FONT_RASTER_OK)
            return 2;
        if (snprintf(ppm, sizeof ppm, "%s_render.ppm", names[fi]) >=
            (int)sizeof ppm)
            return 2;
        dump_ppm(outdir, ppm, surf1_mem, &pal, &fnv, &rgbfnv);
        printf("render\t%u\t%s\t%ld\t%ld\t%ld\t%ld\t%016llx\t%016llx\t%s\n",
               fi, names[fi], m2.cells, m2.misses, m2.width, m2.height,
               (unsigned long long)fnv, (unsigned long long)rgbfnv, ppm);

        /* ---- the same pair through the user32 text adapters --------- */
        s2.w = SUR_W; s2.h = SUR_H; s2.pitch = SUR_W;
        s2.indices = surf2_mem;
        d2r_user32_text_ctx_init(&ctx, &font, &sheet, &s2,
                                 sizeof surf2_mem, scratch, m.scratch_bytes);
        if (d2r_user32_text_attach(HDC_BASE + 4u * fi, &ctx) !=
            D2R_USER32_TEXT_OK)
            return 2;
        if (d2r_user32_text_extent(&ctx, SAMPLE, -1, &cx, &cy) !=
            D2R_USER32_TEXT_OK)
            return 2;
        printf("extent\t%u\t%s\t%d\t%d\n", fi, names[fi], cx, cy);

        fill_bg(surf2_mem);
        if (d2r_user32_text_out(&ctx, PEN_X, PEN_Y, SAMPLE, -1, &m2) !=
            D2R_USER32_TEXT_OK)
            return 2;
        printf("natout\t%u\t%s\t%016llx\t%d\n", fi, names[fi],
               (unsigned long long)fnv1a64(surf2_mem, sizeof surf2_mem),
               (int)m2.width);

        /* guest-shaped TextOutA over the real arena */
        {
            const char *g = SAMPLE;
            uint32_t a = A_STR;
            while (*g) d2r_store8(mem, a++, (uint8_t)*g++, 0);
            d2r_store8(mem, a, 0, 0);
            fill_bg(surf2_mem);
            rc = d2r_user32_text_textout_a(mem, HDC_BASE + 4u * fi,
                                           PEN_X, PEN_Y, A_STR, -1);
            printf("guestout\t%u\t%s\t%016llx\t%d\n", fi, names[fi],
                   (unsigned long long)fnv1a64(surf2_mem,
                                               sizeof surf2_mem), rc);
        }

        /* guest-shaped DrawTextA, rect fully containing the sample */
        {
            d2r_store32(mem, A_RECT, (uint32_t)PEN_X, 0);
            d2r_store32(mem, A_RECT + 4u, (uint32_t)PEN_Y, 0);
            d2r_store32(mem, A_RECT + 8u,
                        (uint32_t)(PEN_X + m.width + 8), 0);
            d2r_store32(mem, A_RECT + 12u,
                        (uint32_t)(PEN_Y + m.height + 8), 0);
            fill_bg(surf2_mem);
            rc = d2r_user32_text_draw_text_a(mem, HDC_BASE + 4u * fi,
                                             A_STR, -1, A_RECT,
                                             D2R_DT_TOP | D2R_DT_LEFT);
            printf("drawtext\t%u\t%s\t%d\t%016llx\n", fi, names[fi], rc,
                   (unsigned long long)fnv1a64(surf2_mem,
                                               sizeof surf2_mem));
        }

        d2r_user32_text_detach(HDC_BASE + 4u * fi);
        d2r_dc6_free(&sheet);
        free(tbuf);
        free(dbuf);
    }

    d2r_user32_text_reset();
    d2r_mem_destroy(mem);
    printf("done\t%u\n", NFONTS);
    return 0;
}
"""


# ------------------------------------------------------------------------ #
# Harness build + drive                                                    #
# ------------------------------------------------------------------------ #

RUNTIME_SRCS = ["tbl", "font_tbl", "dc6", "font_raster", "raster",
                "palette", "address_space", "user32_text_adapters",
                "user32shim", "winshim", "dispatch", "cpu", "pe_image"]


def make_run_dir() -> Path:
    d = OUTBASE / ("run-%s-%s" % (datetime.now().strftime("%Y%m%d-%H%M%S"),
                                  uuid.uuid4().hex[:8]))
    d.mkdir(parents=True, exist_ok=False)
    return d


def compile_harness(run_dir: Path, cc: str) -> Path:
    exe = run_dir / ("font_pair_harness_" + cc)
    cmd = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
           "-pthread", "-I", str(REPO / "runtime/include"),
           "-o", str(exe), str(run_dir / "font_pair_harness.c")]
    cmd += [str(REPO / "runtime/src" / (m + ".c")) for m in RUNTIME_SRCS]
    subprocess.run(cmd, check=True, capture_output=True, text=True)
    return exe


def parse_tsv(text: str) -> dict:
    out = {"tbl": {}, "dc6": {}, "pair": {}, "cell": {}, "frames": {},
           "render": {}, "extent": {}, "natout": {}, "guestout": {},
           "drawtext": {}, "done": None}
    for line in text.splitlines():
        f = line.split("\t")
        k = f[0]
        if k == "done":
            out["done"] = int(f[1])
        elif k == "tbl":
            out["tbl"][f[2]] = {"len": int(f[3]), "version": int(f[4]),
                                "locale": int(f[5]), "hdrH": int(f[6]),
                                "hdrW": int(f[7]), "glyphs": int(f[8])}
        elif k == "dc6":
            out["dc6"][f[2]] = {"dirs": int(f[3]), "fpd": int(f[4]),
                                "frames": int(f[5])}
        elif k == "pair":
            out["pair"][f[2]] = dict(zip(
                ("bad_at", "code_mm", "frame_mm", "not_present",
                 "frame_oor", "h_mm", "lookup_mm"),
                (int(v) for v in f[3:10])))
        elif k == "cell":
            out["cell"][f[2]] = (int(f[3]), int(f[4]))
        elif k == "frames":
            out["frames"][f[2]] = {"decoded": int(f[3]),
                                   "fnv": int(f[4], 16)}
        elif k == "render":
            out["render"][f[2]] = {"cells": int(f[3]), "misses": int(f[4]),
                                   "w": int(f[5]), "h": int(f[6]),
                                   "fnv": int(f[7], 16),
                                   "rgbfnv": int(f[8], 16), "file": f[9]}
        elif k == "extent":
            out["extent"][f[2]] = (int(f[3]), int(f[4]))
        elif k == "natout":
            out["natout"][f[2]] = {"fnv": int(f[3], 16), "width": int(f[4])}
        elif k == "guestout":
            out["guestout"][f[2]] = {"fnv": int(f[3], 16), "rc": int(f[4])}
        elif k == "drawtext":
            out["drawtext"][f[2]] = {"rc": int(f[3]), "fnv": int(f[4], 16)}
    return out


def run_harness(exe: Path, outdir: Path, fontdir: Path) -> dict:
    outdir.mkdir(parents=True, exist_ok=True)
    proc = subprocess.run([str(exe), str(outdir), str(fontdir)],
                          capture_output=True, text=True)
    if proc.returncode != 0:
        raise AssertionError("harness failed (%d): %s"
                             % (proc.returncode, proc.stderr[-500:]))
    return parse_tsv(proc.stdout)


def staging_fonts():
    """[(name, tbl_path, dc6_path)] when the full run-001 set exists."""
    found = []
    for name, _hh, _cell in FONTS:
        t = STAGING / REL / (name + ".tbl")
        d = STAGING / REL / (name + ".DC6")
        if not (t.exists() and d.exists()):
            return None
        found.append((name, t, d))
    return found


# ------------------------------------------------------------------------ #
# Truth-model unit tests (always run; authored fixtures only)              #
# ------------------------------------------------------------------------ #

class TruthModelTest(unittest.TestCase):
    RECS = [(0x41, 5, 9, 1, 1), (0x42, 6, 9, 1, 0), (0x20, 4, 9, 1, 2)]
    FRAMES = [
        (2, 2, bytes([1, 2, 0, 4]), 0),          # transparent run
        (3, 2, bytes([5, 6, 7, 8, 9, 10]), 0),   # opaque runs
        (2, 2, bytes([11, 12, 13, 14]), 1),      # flipped orientation
    ]

    def test_fnv1a64_vectors(self):
        self.assertEqual(fnv1a64(b""), 0xCBF29CE484222325)
        self.assertEqual(fnv1a64(b"a"), 0xAF63DC4C8601EC8C)
        self.assertEqual(fnv1a64(b"foobar"), 0x85944171F73967E8)

    def test_font_tbl_mini_reader_round_trip(self):
        data = build_font_tbl(self.RECS, height=9, width=17)
        hdr, recs = read_font_tbl(data)
        self.assertEqual(hdr, {"version": 1, "locale": 0x01000000,
                               "height": 9, "width": 17})
        self.assertEqual(len(data), 12 + 3 * 14)
        for got, want in zip(recs, self.RECS):
            self.assertEqual(got["code"], want[0])
            self.assertEqual(got["width"], want[1])
            self.assertEqual(got["height"], want[2])
            self.assertEqual(got["present"], want[3])
            self.assertEqual(got["frame"], want[4])   # non-identity

    def test_dc6_mini_decoder_orientations_and_runs(self):
        data = build_dc6(self.FRAMES)
        got = decode_dc6(data)
        self.assertEqual([f[:2] for f in got],
                         [(2, 2), (3, 2), (2, 2)])
        # bottom-up storage restores to the authored row-major image;
        # the transparent run decodes to 0
        self.assertEqual(got[0][2], bytes([1, 2, 0, 4]))
        # opaque runs verbatim
        self.assertEqual(got[1][2], bytes([5, 6, 7, 8, 9, 10]))
        # flipped frame (top-down storage) restores identically
        self.assertEqual(got[2][2], bytes([11, 12, 13, 14]))

    def test_compose_follows_advance_and_transparency(self):
        _, recs = read_font_tbl(build_font_tbl(self.RECS))
        frames = decode_dc6(build_dc6(self.FRAMES))
        by_code = {g["code"]: g for g in recs}   # code-addressed lookup
        surf, cells, width, height = compose(by_code, frames,
                                             [0x41, 0x20])
        # 0x41 -> frame 1 (3x2 opaque); 0x20 -> frame 2 (2x2 flipped)
        self.assertEqual(cells, 2)
        self.assertEqual(width, 5 + 4)        # advance sum
        self.assertEqual(height, 2)           # max frame h
        w, h, px = frames[1]
        for yy in range(h):
            for xx in range(w):
                self.assertEqual(surf[(PEN_Y + yy) * SUR_W + PEN_X + xx],
                                 px[yy * w + xx])
        # 'A' advance 5: 'space' frame draws from pen+5 on
        w2, h2, px2 = frames[2]
        self.assertEqual(surf[(PEN_Y + 0) * SUR_W + PEN_X + 5],
                         px2[0])


# ------------------------------------------------------------------------ #
# Real-tier tests (SKIP when the read-only staging is absent)              #
# ------------------------------------------------------------------------ #

@unittest.skipUnless(
    staging_fonts() is not None and shutil.which("gcc") is not None,
    "real font staging absent (explicit extraction not run): see "
    "docs/fleet/FONT_REAL_PAIR.md")
class RealFontPairTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.run_dir = make_run_dir()
        (cls.run_dir / "font_pair_harness.c").write_text(HARNESS_C)
        cls.fonts = staging_fonts()
        cls.exes = {}
        for cc in ("gcc", "clang"):
            if shutil.which(cc) is None:
                continue
            cls.exes[cc] = compile_harness(cls.run_dir, cc)
        cls.results = {}
        for name, tpath, dpath in cls.fonts:
            hdr, recs = read_font_tbl(tpath.read_bytes())
            frames = decode_dc6(dpath.read_bytes())
            cls.results[name] = {
                "hdr": hdr, "recs": recs, "frames": frames,
                "gcc": run_harness(cls.exes["gcc"],
                                   cls.run_dir / "out_gcc", STAGING),
                "rerun": run_harness(cls.exes["gcc"],
                                     cls.run_dir / "out_gcc2", STAGING),
            }
            if "clang" in cls.exes:
                cls.results[name]["clang"] = run_harness(
                    cls.exes["clang"], cls.run_dir / "out_clang", STAGING)

    def _codes(self):
        return [ord(c) for c in SAMPLE]

    # -- pair invariants + header facts -----------------------------------

    def test_01_pair_invariants_and_header_facts(self):
        for name, hh, cell in FONTS:
            res = self.results[name]
            r = res["gcc"]
            self.assertEqual(r["done"], len(FONTS))
            # header: 12+256*14 bytes, documented facts
            self.assertEqual(r["tbl"][name]["len"], 12 + 256 * 14)
            self.assertEqual(r["tbl"][name]["version"], 1)
            self.assertEqual(r["tbl"][name]["locale"], 0x01000000)
            self.assertEqual(r["tbl"][name]["hdrH"], hh)
            self.assertEqual(r["tbl"][name]["hdrW"], 20)
            self.assertEqual(r["tbl"][name]["glyphs"], 256)
            # sheet: 1 direction x 256 frames
            self.assertEqual(r["dc6"][name],
                             {"dirs": 1, "fpd": 256, "frames": 256})
            # PAIR: every invariant holds on every record
            self.assertEqual(r["pair"][name], {
                "bad_at": 0, "code_mm": 0, "frame_mm": 0,
                "not_present": 0, "frame_oor": 0, "h_mm": 0,
                "lookup_mm": 0})
            # uniform sheet cell == pinned == Python mini-decoder's view
            self.assertEqual(r["cell"][name], cell)
            self.assertEqual({(w, h) for w, h, _ in res["frames"]},
                             {cell})
            # Python-side agreement with the mini reader
            self.assertEqual(res["hdr"]["height"], hh)
            self.assertEqual(len(res["recs"]), 256)
            for i, g in enumerate(res["recs"]):
                self.assertEqual(g["code"], i)     # stock Latin identity
                self.assertEqual(g["frame"], i)    # (never relied on)
                self.assertEqual(g["present"], 1)
                self.assertEqual(g["height"], hh)  # == header height
                self.assertLess(g["frame"], 256)   # resolves in-sheet
            # advance range facts (frame width is NOT the advance)
            self.assertTrue(all(0 < g["width"] < cell[0] + 32
                                for g in res["recs"]))

    # -- every frame decodes to the Python mini-decoder's pixels ---------

    def test_02_all_frames_decode_to_python_truth(self):
        for name, _hh, _cell in FONTS:
            res = self.results[name]
            fr = res["gcc"]["frames"][name]
            self.assertEqual(fr["decoded"], 256)
            self.assertEqual(fr["fnv"], frames_fnv(res["frames"]),
                             "%s frames fnv" % name)
            self.assertEqual("%016x" % fr["fnv"], PINS[name][0])

    # -- the sample render is cell-exact vs the compose truth -------------

    def test_03_render_cell_exact_ppm_and_fnv(self):
        codes = self._codes()
        for name, _hh, cell in FONTS:
            res = self.results[name]
            row = res["gcc"]["render"][name]
            surf, cells, width, height = compose(res["recs"],
                                                 res["frames"], codes)
            msg = "%s render" % name
            self.assertEqual(row["cells"], cells, msg + " cells")
            self.assertEqual(row["misses"], 0, msg + " misses")
            self.assertEqual(row["w"], width, msg + " width")
            self.assertEqual(row["h"], height, msg + " height")
            self.assertEqual(height, cell[1])     # uniform cell height
            self.assertEqual(row["fnv"], fnv1a64(bytes(surf)),
                             msg + " fnv")
            self.assertEqual(row["rgbfnv"],
                             fnv1a64(bytes(b for i in surf
                                           for b in (i, i, i))),
                             msg + " rgbfnv")
            self.assertEqual("%016x" % row["fnv"], PINS[name][1])
            ppm = (self.run_dir / "out_gcc" / row["file"]).read_bytes()
            self.assertEqual(ppm, ppm_bytes(surf), msg + " ppm")

    # -- the same pair through the user32 text adapters -------------------

    def test_04_user32_adapters_agree_with_font_raster(self):
        for name, hh, _cell in FONTS:
            res = self.results[name]
            r = res["gcc"]
            render = r["render"][name]
            self.assertEqual(r["extent"][name],
                             (render["w"], render["h"]),
                             "%s extent" % name)
            self.assertEqual(r["natout"][name]["fnv"], render["fnv"],
                             "%s native TextOut-class fnv" % name)
            self.assertEqual(r["natout"][name]["width"], render["w"])
            guest = r["guestout"][name]
            self.assertEqual(guest["rc"], 1, "%s guest TextOutA rc" % name)
            self.assertEqual(guest["fnv"], render["fnv"],
                             "%s guest TextOutA fnv" % name)
            dt = r["drawtext"][name]
            self.assertEqual(dt["rc"], hh,
                             "%s DrawTextA returns header line advance"
                             % name)
            self.assertEqual(dt["fnv"], render["fnv"],
                             "%s DrawTextA fnv" % name)

    # -- determinism: reruns + both compilers ------------------------------

    @staticmethod
    def _volatile_free(res: dict) -> list:
        return res

    def test_05_stable_across_reruns_and_compilers(self):
        for name, _hh, _cell in FONTS:
            res = self.results[name]
            self.assertEqual(res["gcc"], res["rerun"],
                             "%s gcc rerun" % name)
            if "clang" not in res:
                continue
            self.assertEqual(res["gcc"], res["clang"],
                             "%s clang" % name)
            for row in res["gcc"]["render"].values():
                a = (self.run_dir / "out_gcc" / row["file"]).read_bytes()
                b = (self.run_dir / "out_clang" / row["file"]).read_bytes()
                self.assertEqual(a, b, "%s %s" % (name, row["file"]))

    @classmethod
    def tearDownClass(cls):
        # plain-text evidence summary under build/ (no game bytes:
        # counts, metrics, hashes only)
        lines = ["# glm2-font-real-pair evidence summary", ""]
        for name, hh, cell in FONTS:
            res = cls.results[name]
            r = res["gcc"]
            lines.append("pair %s (hdrH=%d cell=%dx%d)" % (name, hh,
                                                           cell[0],
                                                           cell[1]))
            lines.append("  tbl len=%d version=%d locale=%#x glyphs=%d"
                         % (r["tbl"][name]["len"],
                            r["tbl"][name]["version"],
                            r["tbl"][name]["locale"],
                            r["tbl"][name]["glyphs"]))
            lines.append("  dc6 dirs=%d fpd=%d frames=%d decoded=%d "
                         "frames_fnv=%016x"
                         % (r["dc6"][name]["dirs"], r["dc6"][name]["fpd"],
                            r["dc6"][name]["frames"],
                            r["frames"][name]["decoded"],
                            r["frames"][name]["fnv"]))
            p = r["render"][name]
            lines.append("  render '%s' cells=%d misses=%d w=%d h=%d "
                         "fnv=%016x rgbfnv=%016x"
                         % (SAMPLE, p["cells"], p["misses"], p["w"],
                            p["h"], p["fnv"], p["rgbfnv"]))
            lines.append("  extent=%s natout=%016x guestout=%016x "
                         "drawtext=%016x (rc=%d)"
                         % (r["extent"][name],
                            r["natout"][name]["fnv"],
                            r["guestout"][name]["fnv"],
                            r["drawtext"][name]["fnv"],
                            r["drawtext"][name]["rc"]))
            lines.append("")
        (cls.run_dir / "evidence.txt").write_text("\n".join(lines) + "\n")
        print("font-real-pair: artifacts in %s" % cls.run_dir)


if __name__ == "__main__":
    unittest.main(verbosity=2)
