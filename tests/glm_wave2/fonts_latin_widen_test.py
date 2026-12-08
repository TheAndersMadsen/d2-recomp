#!/usr/bin/env python3
"""REAL strings x ALL 14 latin font pairs -> rendered text evidence (wave 44
glm2-fonts-latin-widen).

Same harness pattern as the landed glm2-font-real-render lane (its
tests/glm_wave2/font_real_render_test.py is read-only prior art), widened
from the 4 stock pairs (font16/24/30/42) to ALL 14 latin pairs in
d2data.mpq data\\local\\font\\latin:

    font16 font24 font30 font42                 (prior lane's 4)
    font6 font8 fontexocet8 fontexocet10
    fontformal10 fontformal11 fontformal12
    fontingamechat fontridiculous ReallyTheLastSucker

Pipeline (unchanged contract):

    d2r_tbl_open(real ENG string.tbl) -> d2r_tbl_at ITERATION -> first
      printable-ASCII record of every length 1..12 (12 real strings)
    per pair: d2r_font_tbl_open + d2r_dc6_parse, ALL frames decoded
      (running FNV == Python mini-decoder == pins)
    probe renders: every distinct string code ALONE on a frame-sized
      unclipped surface; byte-exact vs the Python compose of the real
      DC6 frame at the pen + per-pixel PPM read-back
    string renders: asis / skip (MISS_SKIP, miss code 0x100 at vlen/2) /
      stop (MISS_STOP) on measure()-sized surfaces; FNV + rgb FNV + P6
      PPM byte-exact vs the sequential compose
    asis ALSO through the guest DrawTextA body
      (d2r_user32_text_draw_text_a, real d2r arena, rect == surface,
      DT_TOP|DT_LEFT): rc == header line advance, FNV == font_raster

Named findings this lane pins (facts only, no game bytes tracked):
  * ReallyTheLastSucker.tbl is byte-identical to font6.tbl (same SHA-256)
    and its d2data.mpq sheet decodes to font6's exact pixels -- a rename.
  * The patch_d2.mpq shadow copy of ReallyTheLastSucker.dc6 carries a
    corrupted frame-length field (frame 178 declares 537,100,825 RLE
    bytes, 6,710 available): d2r_dc6_parse rejects the WHOLE sheet
    ("truncated dc6") -- the same finding ASSET_CENSUS.md recorded.  The
    d2data.mpq copy this lane renders is healthy.

Real assets are staged ONCE into build/glm2-fonts-latin-widen/run-001/
(the 4 known pairs + string.tbl reflink-copied from the landed lanes'
READ-ONLY stagings, the 10 new pairs extracted via tools/mpq.py); see
docs/fleet/FONTS_LATIN_WIDEN.md for the exact commands.  Suite is SKIP
(never FAIL) when that staging is absent.  Stdout/TSV carries NO game
bytes: record numbers, lengths, metrics, FNV-1a-64 hashes only.

Run:  python3 tests/glm_wave2/fonts_latin_widen_test.py [-v]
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
    "FONTS_LATIN_WIDEN_STAGING",
    str(REPO / "build/glm2-fonts-latin-widen/run-001")))
FONT_DIR = STAGING / "font"
TBL_PATH = STAGING / "string.tbl"
SHADOW_DC6 = STAGING / "shadow" / "ReallyTheLastSucker.patch_d2.dc6"
OUTBASE = REPO / "build/glm2-fonts-latin-widen"

REL = "data/local/font/latin"

# The 14 latin pairs, in evidence order: the prior lane's 4 (cross-lane
# pins from FONT_REAL_PAIR.md run-001) + the 10 new ones (this lane's
# run-001 exploration; hdrh = TBL header height byte == glyph height ==
# DrawTextA line advance; cell = the sheet's uniform frame cell; zerow =
# glyphs with advance width 0 -- fontexocet8 really ships 5).
#     name, dc6 name, hdrh, hdrw, cell, zerow, all-frames running FNV
FONTS = [
    ("font16",              "font16.DC6",              10, 20, (14, 16), 0,
     "6bf39c0a0a9010ff"),
    ("font24",              "font24.DC6",              15, 20, (22, 26), 0,
     "0a4dc08e9faf646c"),
    ("font30",              "font30.DC6",              19, 20, (29, 30), 0,
     "4bf11c191b5e0409"),
    ("font42",              "font42.DC6",              27, 20, (39, 41), 0,
     "8b06d1bf41843758"),
    ("font6",               "font6.DC6",                7, 20, (9, 11),  0,
     "d5f3f56c716fd18f"),
    ("font8",               "font8.DC6",               14,  8, (15, 14), 0,
     "7fda9f06bdd49c80"),
    ("fontexocet8",         "fontexocet8.DC6",         13,  8, (13, 13), 5,
     "da18a92a6b5459aa"),
    ("fontexocet10",        "fontexocet10.DC6",        10, 20, (17, 18), 0,
     "e8ea03e997b0c951"),
    ("fontformal10",        "fontformal10.DC6",        15,  9, (15, 15), 0,
     "66dd3a91c4c275b8"),
    ("fontformal11",        "fontformal11.DC6",        16,  1, (18, 16), 0,
     "735f0a97e7c5169c"),
    ("fontformal12",        "fontformal12.DC6",        20, 12, (35, 30), 0,
     "948a75f5ce196828"),
    ("fontingamechat",      "fontingamechat.dc6",      15,  9, (16, 15), 0,
     "5ce5ccb5a9786c72"),
    ("fontridiculous",      "fontridiculous.DC6",       7, 20, (12, 14), 0,
     "d0ff3e3a4e7ce997"),
    ("ReallyTheLastSucker", "ReallyTheLastSucker.dc6",  7, 20, (9, 11),  0,
     "d5f3f56c716fd18f"),   # == font6: same TBL bytes, same decoded pixels
]
# The first four frame FNVs must equal the FONT_REAL_PAIR.md pins (the
# very same real bytes feeding both lanes).
CROSS_LANE_PINS = {
    "font16": "6bf39c0a0a9010ff",
    "font24": "0a4dc08e9faf646c",
    "font30": "4bf11c191b5e0409",
    "font42": "8b06d1bf41843758",
}
SHADOW_SHA256 = ("c275be21a9cf3d34721f21a90af0c360d6"
                 "db9882521ee4980005da7ec3d71a2b")
PINNED_TBL_COUNT = 5391  # d2data eng string.tbl (TBL_REAL_VERIFY.md)

N_LENGTHS = 12            # string lengths 1..12, one real string each
MAX_SEL_LEN = 64
MISS_CODE = 0x100         # absent: all 14 pairs map codes 0x00..0xFF only

# Shared constants with the generated harness (kept literally in sync).
SUR_BG = 0x0A             # probe pixel checks pin every glyph absolutely;
                          # a glyph pixel colliding with the background
                          # would show as a compose mismatch.
PEN_X, PEN_Y, MARGIN = 8, 8, 8

HEADER_SIZE, NODE_SIZE = 21, 17  # string-TBL layout (d2r/tbl.h)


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


def dc6_parse_check(data: bytes):
    """Mirror d2r_dc6_parse's layout validation: returns the index of the
    first frame whose declared RLE length overruns the buffer, or None."""
    dirs = struct.unpack_from("<i", data, 16)[0]
    fpd = struct.unpack_from("<i", data, 20)[0]
    if dirs <= 0 or fpd <= 0:
        return -1
    ptrs = struct.unpack_from("<%dI" % (dirs * fpd), data, 24)
    for i, p in enumerate(ptrs):
        if p + 32 > len(data):
            return i
        length, = struct.unpack_from("<I", data, p + 28)
        if p + 32 + length + 3 > len(data):
            return i
    return None


def decode_dc6(data: bytes):
    """Mini DC6 frame decoder: [(w, h, row-major pixel bytes)] in frame
    order (pointers honored).  Index 0 pixels are the transparent value."""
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


def frames_fnv(frames) -> int:
    """Running FNV over every frame's pixels in frame order."""
    h = 0xCBF29CE484222325
    for _w, _h, px in frames:
        h = fnv1a64(px, h)
    return h


def resolves(g, nframes: int) -> bool:
    """font_raster's resolution rule: a record with present==0 or a frame
    reference outside the sheet is a MISS (like an absent code)."""
    return g is not None and g["present"] != 0 and g["frame"] < nframes


def compose(by_code, frames, codes, sur_w: int, sur_h: int):
    """font_raster contract by hand: top-aligned whole frames at the pen,
    advance = record width (0 stays put -- real zero-advance glyphs),
    index 0 transparent, raster-clip to the surface.  Later glyphs
    OVERWRITE earlier ink where their opaque pixels land.  Returns
    (surface bytearray, cells, width, height)."""
    surf = bytearray([SUR_BG]) * (sur_w * sur_h)
    pen, cells, width, height = PEN_X, 0, 0, 0
    for c in codes:
        g = by_code.get(c)
        if not resolves(g, len(frames)):
            continue                        # caller models the miss
        fw, fh, px = frames[g["frame"]]
        for yy in range(fh):
            for xx in range(fw):
                idx = px[yy * fw + xx]
                if idx == 0:
                    continue
                X, Y = pen + xx, PEN_Y + yy
                if 0 <= X < sur_w and 0 <= Y < sur_h:
                    surf[Y * sur_w + X] = idx
        pen += g["width"]
        width += g["width"]
        cells += 1
        height = max(height, fh)
    return surf, cells, width, height


def compose_fitted(by_code, frames, codes):
    """compose() on the measure-derived surface: w = pen + advance sum +
    margin, h = pen + max frame height + margin (the harness sizes its
    surfaces from d2r_font_raster_measure exactly like this)."""
    w = sum(by_code[c]["width"] for c in codes)
    h = max((frames[by_code[c]["frame"]][1] for c in codes), default=0)
    return compose(by_code, frames, codes, PEN_X + w + MARGIN,
                   PEN_Y + h + MARGIN)


def ppm_bytes(surf, w: int, h: int) -> bytes:
    """Grayscale-identity palette (index -> r=g=b=index) P6 PPM."""
    payload = bytes(b for i in surf for b in (i, i, i))
    return b"P6\n%d %d\n255\n" % (w, h) + payload


def iter_records(data: bytes):
    """Documented-layout mini-reader mirroring d2r_tbl_at's iteration:
    yields (n, record_number, value_bytes); value None = inactive record.
    Never uses the (once-refuted, since-recovered) hash path -- record
    order reaches every string."""
    count, = struct.unpack_from("<H", data, 2)
    for n in range(count):
        slot, = struct.unpack_from("<H", data, HEADER_SIZE + 2 * n)
        base = HEADER_SIZE + 2 * count + NODE_SIZE * slot
        if not data[base]:
            yield n, None, None
            continue
        record, = struct.unpack_from("<H", data, base + 1)
        val_off, = struct.unpack_from("<I", data, base + 11)
        val_len, = struct.unpack_from("<H", data, base + 15)
        yield n, record, data[val_off:val_off + val_len - 1]


def select_strings(data: bytes):
    """The deterministic selection the harness implements: for every
    length 1..N_LENGTHS, the FIRST record in iteration order whose value
    is exactly that many printable-ASCII bytes.  Returns {L: (record,
    value)}; lengths with no such record are simply absent (both sides
    agree, and the real ENG string.tbl has all of 1..12)."""
    want = set(range(1, N_LENGTHS + 1))
    out: dict[int, tuple[int, bytes]] = {}
    for _n, record, val in iter_records(data):
        if val is None:
            continue
        L = len(val)
        if L in want and all(0x20 <= b <= 0x7E for b in val):
            out[L] = (record, val)
            want.discard(L)
            if not want:
                break
    return out


def probes_for(selected: dict) -> list[int]:
    """Probe codes: the DISTINCT codes of the selected strings, in
    first-appearance order, lengths ascending (harness-identical)."""
    seen: set[int] = set()
    probes: list[int] = []
    for L in sorted(selected):
        for b in selected[L][1]:
            if b not in seen:
                seen.add(b)
                probes.append(b)
    return probes


def miss_truth(val: bytes, variant: str) -> list[int]:
    """The codes a miss-free compose must reproduce for `variant`."""
    s = list(val)
    if variant == "asis":
        return s
    k = len(s) // 2
    if variant == "skip":            # MISS_SKIP: nothing drawn, advance 0
        return s[:k] + s[k + 1:]
    return s[:k]                     # MISS_STOP: string ends at the miss


def miss_codes(val: bytes) -> list[int]:
    """The code list actually handed to the renderer for skip/stop: the
    byte at vlen/2 REPLACED by the miss code (length preserved)."""
    s = list(val)
    k = len(s) // 2
    return s[:k] + [MISS_CODE] + s[k + 1:]


def absent_code(by_code, start: int = 0x100) -> int:
    """First code >= start with no glyph record (the harness picks the
    same code the same way)."""
    c = start
    while c in by_code:
        c += 1
    return c


# ---------------- authored fixture builders (truth-model tests only) ---- #

def build_font_tbl(records, version=1, locale=0x01000000,
                   height=10, width=20) -> bytes:
    """records: (code, w, h, present, frame) tuples, documented layout."""
    out = bytearray(b"Woo!" + struct.pack("<HIBB", version, locale,
                                          height, width))
    for code, w, h, p, f in records:
        out += struct.pack("<HBBBBHHI", code, 0, w, h, p, 0, f, 0)
    return bytes(out)


def rle_row(row: bytes) -> bytes:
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


def build_synthetic_tbl(records, inactive=()) -> bytes:
    """Authored string TBL per the documented layout (menu-text-e2e
    pattern): sdbm-free, NUL-inclusive value lengths, absolute offsets,
    hash_size = count + 1, identity slots."""
    count = len(records)
    hash_size = count + 1
    blob_off = HEADER_SIZE + 2 * count + NODE_SIZE * hash_size
    blob, nodes = bytearray(), bytearray(NODE_SIZE * hash_size)
    for n, (key, val) in enumerate(records):
        kb = key.encode("ascii") + b"\0"
        vb = val.encode("ascii") + b"\0"
        key_off = blob_off + len(blob)
        blob += kb
        val_off = blob_off + len(blob)
        blob += vb
        base = n * NODE_SIZE
        nodes[base] = 0 if n in inactive else 1
        struct.pack_into("<HIIIH", nodes, base + 1,
                         n, 0, key_off, val_off, len(vb))
    head = struct.pack("<HHIBIII", 0, count, hash_size, 1,
                       blob_off, hash_size, 0)
    out = bytearray(head + struct.pack(f"<{count}H", *range(count))
                    + nodes + blob)
    struct.pack_into("<I", out, 17, len(out))
    return bytes(out)


# ------------------------------------------------------------------------ #
# The generated C harness (NOT tracked; built into the per-run dir)        #
# ------------------------------------------------------------------------ #

HARNESS_C = r"""
/* fonts_latin_widen_harness.c — generated by
 * tests/glm_wave2/fonts_latin_widen_test.py (wave 44
 * glm2-fonts-latin-widen).  NOT tracked; lives (with all PPM evidence)
 * under build/.
 *
 * ALL 14 latin pairs x REAL strings through the landed pipeline (the
 * font-real-render pattern, widened):
 *
 *   d2r_tbl_open(real ENG string.tbl) -> d2r_tbl_at ITERATION -> the
 *     first printable-ASCII record of every length 1..NLENGTHS
 *   per pair (14, staging under FONTS_LATIN_WIDEN_STAGING):
 *      d2r_font_tbl_open + d2r_dc6_parse (pair scan + ALL frames
 *      decoded, running FNV; a pair whose sheet fails to open or
 *      decode is REPORTED and skipped, never fatal)
 *      -> probe renders: every distinct string code that resolves,
 *         ALONE, frame-sized unclipped surface, d2r_font_raster_text
 *      -> string renders: asis / skip (MISS_SKIP at vlen/2, miss code
 *         0x100 = absent from every pair) / stop (MISS_STOP),
 *         d2r_font_raster_text, surface from d2r_font_raster_measure
 *      -> asis ALSO through the guest DrawTextA body
 *         (d2r_user32_text_draw_text_a, rect == the whole surface,
 *         DT_TOP|DT_LEFT): rc == header line advance, FNV-identical
 *   optional SHADOW argv[4]: parse one extra DC6 (the corrupt
 *     patch_d2.mpq shadow copy) and REPORT the error, never fatal.
 *
 * Stdout carries NO game bytes (record numbers, lengths, metrics,
 * FNV-1a-64 only).  TSV rows (TAB-separated, first token keyed):
 *   tbl<T>count<T>active
 *   sel<T>L<T>record<T>vlen            (L ascending 1..NLENGTHS)
 *   pair<T>fi<T>hdrh<T>hdrw<T>glyphs<T>bad_at<T>code_mm<T>frame_mm<T>
 *       not_present<T>frame_oor<T>h_mm<T>lookup_mm<T>cellw<T>cellh<T>
 *       zerow<T>misscode<T>openrc<T>badframes<T>firstbad
 *   frames<T>fi<T>decoded<T>fnv
 *   probeskip<T>fi<T>n                 (string codes with no record)
 *   probe<T>fi<T>k<T>file<T>fnv<T>rgbfnv<T>cells<T>misses<T>width<T>height
 *   ppm<T>fi<T>i<T>variant<T>file<T>fnv<T>rgbfnv<T>cells<T>misses<T>
 *       width<T>height
 *   drawtext<T>fi<T>i<T>rc<T>fnv
 *   shadow<T>rc<T>errstr               (only with argv[4])
 *   done<T>fonts<T>strings
 *
 * Usage: fonts_latin_widen_harness OUTDIR FONTDIR TBLPATH [SHADOWDC6]
 */
#include "d2r/tbl.h"
#include "d2r/font_tbl.h"
#include "d2r/dc6.h"
#include "d2r/font_raster.h"
#include "d2r/raster.h"
#include "d2r/user32_text_adapters.h"
#include "d2r/video_driver.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NLENGTHS    12u
#define MAX_SEL_LEN 64u
#define MISS_CODE   0x100u
#define PEN_X       8
#define PEN_Y       8
#define MARGIN      8
#define SUR_BG      0x0A
#define NFONTS      14u
#define HDC_BASE    0x00020000u
#define ARENA       0x00100000u
#define A_STR       0x00010000u
#define A_RECT      0x00010100u
#define SCRATCH_CAP 8192u

static uint8_t scratch[SCRATCH_CAP];
static uint32_t row32[8192];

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

/* Render `codes` at (PEN_X, PEN_Y) on a fresh SUR_BG surface of w*h,
 * palette-apply to RGB, write the PPM, hash both views. */
static int render_dump(const d2r_font_tbl *font, const d2r_dc6 *sheet,
                       const uint16_t *codes, size_t n, uint8_t miss_policy,
                       const d2r_palette *pal, const char *outdir,
                       const char *filename, uint32_t w, uint32_t h,
                       d2r_font_raster_metrics *mm, uint64_t *fnv,
                       uint64_t *rgbfnv) {
    d2r_font_raster_opts opts;
    d2r_surface s;
    uint8_t *mem, *payload;
    uint64_t ifnv, rfnv;
    char path[512];
    FILE *f;
    uint32_t x, y;
    int rc;

    d2r_font_raster_opts_init(&opts, scratch, sizeof scratch);
    opts.miss_policy = miss_policy;
    mem = malloc((size_t)w * h);
    payload = malloc((size_t)w * h * 3u);
    if (mem == NULL || payload == NULL) return -1;
    memset(mem, SUR_BG, (size_t)w * h);
    s.w = w;
    s.h = h;
    s.pitch = w;
    s.indices = mem;
    rc = d2r_font_raster_text(&s, (size_t)w * h, font, sheet, codes, n,
                              PEN_X, PEN_Y, &opts, mm);
    if (rc != D2R_FONT_RASTER_OK) {
        fprintf(stderr, "harness: render %s failed: %s\n", filename,
                d2r_font_raster_errstr(rc));
        free(mem);
        free(payload);
        return -1;
    }
    ifnv = fnv1a64(mem, (size_t)w * h);
    for (y = 0; y < h; y++) {
        d2r_palette_apply_row(pal, mem + (size_t)y * w, row32, w);
        for (x = 0; x < w; x++) {
            size_t o = ((size_t)y * w + x) * 3u;
            payload[o] = d2r_rgba_r(row32[x]);
            payload[o + 1] = d2r_rgba_g(row32[x]);
            payload[o + 2] = d2r_rgba_b(row32[x]);
        }
    }
    rfnv = fnv1a64(payload, (size_t)w * h * 3u);
    if (snprintf(path, sizeof path, "%s/%s", outdir, filename) >=
        (int)sizeof path) {
        free(mem);
        free(payload);
        return -1;
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        free(mem);
        free(payload);
        return -1;
    }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    fwrite(payload, 1, (size_t)w * h * 3u, f);
    fclose(f);
    *fnv = ifnv;
    *rgbfnv = rfnv;
    free(mem);
    free(payload);
    return 0;
}

int main(int argc, char **argv) {
    const char *outdir, *fontdir, *tblpath;
    static const char *const tbl_names[NFONTS] = {
        "font16", "font24", "font30", "font42",
        "font6", "font8", "fontexocet8", "fontexocet10",
        "fontformal10", "fontformal11", "fontformal12",
        "fontingamechat", "fontridiculous", "ReallyTheLastSucker"
    };
    static const char *const dc6_names[NFONTS] = {
        "font16.DC6", "font24.DC6", "font30.DC6", "font42.DC6",
        "font6.DC6", "font8.DC6", "fontexocet8.DC6", "fontexocet10.DC6",
        "fontformal10.DC6", "fontformal11.DC6", "fontformal12.DC6",
        "fontingamechat.dc6", "fontridiculous.DC6",
        "ReallyTheLastSucker.dc6"
    };
    d2r_palette pal;
    d2r_memory *mem;
    uint8_t *data;
    size_t len = 0;
    char vals[NLENGTHS][MAX_SEL_LEN + 1];
    uint32_t vlens[NLENGTHS], recs[NLENGTHS];
    int have[NLENGTHS];
    uint16_t probes[256];
    int seen[256];
    size_t nprobes = 0;
    unsigned L, i, fi, selected = 0;
    uint32_t n, j;

    if (argc != 4 && argc != 5) {
        fprintf(stderr, "usage: %s OUTDIR FONTDIR TBLPATH [SHADOWDC6]\n",
                argv[0]);
        return 2;
    }
    outdir = argv[1];
    fontdir = argv[2];
    tblpath = argv[3];

    for (i = 0; i < 256; i++)
        pal.c[i] = d2r_rgba_pack((uint8_t)i, (uint8_t)i, (uint8_t)i, 255);
    mem = d2r_mem_create(ARENA);
    if (mem == NULL) {
        fprintf(stderr, "harness: no arena\n");
        return 2;
    }

    /* ---- REAL string TBL: iterate, select one record per length ----- */
    data = slurp(tblpath, &len);
    if (data == NULL) {
        fprintf(stderr, "harness: %s: read failed\n", tblpath);
        return 2;
    }
    {
        d2r_tbl t;
        int rc = d2r_tbl_open(&t, data, len);
        if (rc != D2R_TBL_OK) {
            fprintf(stderr, "harness: %s: %s\n", tblpath,
                    d2r_tbl_errstr(rc));
            return 2;
        }
        printf("tbl\t%u\t%u\n", (unsigned)d2r_tbl_count(&t),
               (unsigned)t.active_count);
        for (L = 0; L < NLENGTHS; L++) have[L] = 0;
        for (n = 0; n < d2r_tbl_count(&t); n++) {
            uint32_t record = 0, vlen = 0;
            const char *key = NULL, *value = NULL;
            rc = d2r_tbl_at(&t, n, &record, &key, &value, &vlen);
            if (rc != D2R_TBL_OK) continue;      /* inactive record    */
            if (vlen < 1u || vlen > NLENGTHS || vlen > MAX_SEL_LEN)
                continue;
            if (have[vlen - 1u]) continue;
            for (j = 0; j < vlen; j++)
                if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E)
                    break;
            if (j < vlen) continue;              /* non-printable      */
            memcpy(vals[vlen - 1u], value, vlen);
            vals[vlen - 1u][vlen] = 0;
            vlens[vlen - 1u] = vlen;
            recs[vlen - 1u] = record;
            have[vlen - 1u] = 1;
        }
    }
    free(data);
    for (L = 0; L < NLENGTHS; L++) {
        if (!have[L]) continue;
        printf("sel\t%u\t%u\t%u\n", (unsigned)(L + 1u),
               (unsigned)recs[L], (unsigned)vlens[L]);
        selected++;
    }

    /* ---- probe codes: distinct string codes, first-appearance ------- */
    for (i = 0; i < 256; i++) seen[i] = 0;
    for (L = 0; L < NLENGTHS; L++) {
        if (!have[L]) continue;
        for (j = 0; j < vlens[L]; j++) {
            uint8_t c = (uint8_t)vals[L][j];
            if (!seen[c]) {
                seen[c] = 1;
                probes[nprobes++] = (uint16_t)c;
            }
        }
    }

    /* ---- ALL 14 REAL font pairs -------------------------------------- */
    for (fi = 0; fi < NFONTS; fi++) {
        char path[512], ppm[64];
        uint8_t *tbuf, *dbuf, *canvas;
        size_t tlen, dlen;
        d2r_font_tbl font;
        d2r_dc6 sheet;
        d2r_user32_text_ctx ctx;
        unsigned code_mm = 0, frame_mm = 0, not_present = 0, frame_oor = 0;
        unsigned h_mm = 0, lookup_mm = 0, bad_at = 0, probe_skip = 0;
        unsigned zerow = 0, badframes = 0;
        int firstbad = -1, openrc = 0;
        uint32_t cellw = 0, cellh = 0, decoded = 0;
        uint16_t misscode = MISS_CODE;
        uint64_t frames_hash = 0xcbf29ce484222325ull;

        if (snprintf(path, sizeof path, "%s/%s/%s.tbl", fontdir, REL_DIR,
                     tbl_names[fi]) >= (int)sizeof path) return 2;
        tbuf = slurp(path, &tlen);
        if (snprintf(path, sizeof path, "%s/%s/%s", fontdir, REL_DIR,
                     dc6_names[fi]) >= (int)sizeof path) return 2;
        dbuf = slurp(path, &dlen);
        if (tbuf == NULL || dbuf == NULL) {
            fprintf(stderr, "harness: %s: read failed\n", tbl_names[fi]);
            return 2;
        }
        if (d2r_font_tbl_open(&font, tbuf, tlen) != D2R_FONT_TBL_OK) {
            fprintf(stderr, "harness: %s: tbl open failed\n",
                    tbl_names[fi]);
            return 2;
        }
        openrc = d2r_dc6_parse(&sheet, dbuf, dlen);
        if (openrc != D2R_DC6_OK)
            fprintf(stderr, "harness: %s: dc6 open: %s\n", dc6_names[fi],
                    d2r_dc6_errstr(openrc));

        /* pair scan: every record resolves (identity is REPORTED, the
         * Python side pins it; the decoders never rely on it) */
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
            if (g.width == 0) zerow++;
            if (d2r_font_tbl_lookup(&font, (uint16_t)i, &gl) !=
                    D2R_FONT_TBL_OK ||
                gl.code != g.code || gl.width != g.width ||
                gl.height != g.height || gl.present != g.present ||
                gl.frame != g.frame)
                lookup_mm++;
        }
        /* per-font miss code: first >= MISS_CODE with no record */
        while (d2r_font_tbl_lookup(&font, misscode, NULL) ==
               D2R_FONT_TBL_OK)
            misscode++;
        for (i = 0; openrc == D2R_DC6_OK && i < sheet.frame_count; i++) {
            if (i == 0) {
                cellw = sheet.frames[0].width;
                cellh = sheet.frames[0].height;
            } else if (sheet.frames[i].width != cellw ||
                       sheet.frames[i].height != cellh) {
                cellw = cellh = 0;
                break;
            }
        }
        printf("pair\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t"
               "%u\t%u\t%u\t%u\t%d\t%u\t%d\n",
               fi, font.height, font.width, (unsigned)font.glyph_count,
               bad_at, code_mm, frame_mm, not_present, frame_oor, h_mm,
               lookup_mm, cellw, cellh, zerow, misscode, openrc,
               badframes, firstbad);

        /* decode EVERY frame (real pixels, running FNV); a failing
         * frame is reported, never fatal */
        canvas = malloc(cellw ? (size_t)cellw * cellh : 1u);
        if (canvas == NULL) return 2;
        for (i = 0; openrc == D2R_DC6_OK && i < sheet.frame_count; i++) {
            long got = d2r_dc6_decode_frame(&sheet, i, canvas,
                                            (size_t)cellw * cellh);
            if (got != (long)((size_t)cellw * cellh)) {
                if (badframes == 0) firstbad = (int)i;
                badframes++;
                continue;
            }
            decoded++;
            {
                size_t npx = (size_t)cellw * cellh, k;
                for (k = 0; k < npx; k++) {
                    frames_hash ^= canvas[k];
                    frames_hash *= 0x100000001b3ull;
                }
            }
        }
        printf("frames\t%u\t%u\t%016llx\n", fi, decoded,
               (unsigned long long)frames_hash);

        /* renders proceed only when the sheet opened AND fully decoded */
        if (openrc == D2R_DC6_OK && badframes == 0) {
            /* probe renders: each distinct resolving code ALONE,
             * frame-sized surface */
            for (i = 0; i < nprobes; i++) {
                d2r_font_glyph g;
                d2r_font_raster_metrics mm;
                uint16_t one[1];
                uint32_t w, h;
                uint64_t fnv, rgbfnv;
                if (d2r_font_tbl_lookup(&font, probes[i], &g) !=
                    D2R_FONT_TBL_OK) {
                    probe_skip++;        /* reported, never fatal    */
                    continue;
                }
                w = PEN_X + sheet.frames[g.frame].width + MARGIN;
                h = PEN_Y + sheet.frames[g.frame].height + MARGIN;
                one[0] = probes[i];
                if (snprintf(ppm, sizeof ppm, "%s_probe%02u.ppm",
                             tbl_names[fi], i) >= (int)sizeof ppm)
                    return 2;
                if (render_dump(&font, &sheet, one, 1u,
                                D2R_FONT_RASTER_MISS_SKIP, &pal, outdir,
                                ppm, w, h, &mm, &fnv, &rgbfnv) != 0)
                    return 2;
                printf("probe\t%u\t%u\t%s\t%016llx\t%016llx\t%ld\t%ld\t"
                       "%ld\t%ld\n", fi, i, ppm,
                       (unsigned long long)fnv,
                       (unsigned long long)rgbfnv, mm.cells, mm.misses,
                       mm.width, mm.height);
            }
        }
        printf("probeskip\t%u\t%u\n", fi, probe_skip);

        /* string renders: asis / skip / stop per selected length */
        for (L = 0; L < NLENGTHS; L++) {
            uint16_t codes[MAX_SEL_LEN], missy[MAX_SEL_LEN];
            size_t ncodes, k;
            if (!have[L] || openrc != D2R_DC6_OK || badframes != 0)
                continue;
            ncodes = vlens[L];
            for (j = 0; j < ncodes; j++)
                codes[j] = (uint16_t)(uint8_t)vals[L][j];
            k = ncodes / 2;
            for (j = 0; j < ncodes; j++)
                missy[j] = (j == k) ? misscode : codes[j];

            /* guest copy of the string for the DrawTextA body */
            {
                uint32_t a = A_STR;
                for (j = 0; j < ncodes; j++)
                    d2r_store8(mem, a++, (uint8_t)vals[L][j], 0);
                d2r_store8(mem, a, 0, 0);
            }

            for (i = 0; i < 3u; i++) {
                static const char *const vars[3] = {
                    "asis", "skip", "stop"
                };
                const uint16_t *cl = (i == 0) ? codes : missy;
                uint8_t policy = (i == 2) ? D2R_FONT_RASTER_MISS_STOP
                                          : D2R_FONT_RASTER_MISS_SKIP;
                d2r_font_raster_metrics mm, measure;
                d2r_font_raster_opts opts;
                uint32_t w, h;
                uint64_t fnv, rgbfnv;
                d2r_font_raster_opts_init(&opts, scratch,
                                          sizeof scratch);
                opts.miss_policy = policy;
                if (d2r_font_raster_measure(&font, &sheet, cl, ncodes,
                                            &opts, &measure) !=
                    D2R_FONT_RASTER_OK)
                    return 2;
                w = PEN_X + (uint32_t)measure.width + MARGIN;
                h = PEN_Y + (uint32_t)measure.height + MARGIN;
                if (snprintf(ppm, sizeof ppm, "%s_%02u_%s.ppm",
                             tbl_names[fi], L, vars[i]) >=
                    (int)sizeof ppm)
                    return 2;
                if (render_dump(&font, &sheet, cl, ncodes, policy, &pal,
                                outdir, ppm, w, h, &mm, &fnv,
                                &rgbfnv) != 0)
                    return 2;
                printf("ppm\t%u\t%u\t%s\t%s\t%016llx\t%016llx\t%ld\t"
                       "%ld\t%ld\t%ld\n", fi, (unsigned)(L + 1u),
                       vars[i], ppm,
                       (unsigned long long)fnv,
                       (unsigned long long)rgbfnv, mm.cells, mm.misses,
                       mm.width, mm.height);

                if (i == 0) {
                    /* the SAME render through the guest DrawTextA body:
                     * rect == the whole surface, DT_TOP|DT_LEFT */
                    d2r_surface s2;
                    uint8_t *mem2 = malloc((size_t)w * h);
                    int rc;
                    if (mem2 == NULL) return 2;
                    memset(mem2, SUR_BG, (size_t)w * h);
                    s2.w = w;
                    s2.h = h;
                    s2.pitch = w;
                    s2.indices = mem2;
                    d2r_user32_text_ctx_init(&ctx, &font, &sheet, &s2,
                                             (size_t)w * h, scratch,
                                             sizeof scratch);
                    if (d2r_user32_text_attach(HDC_BASE,
                                               &ctx) !=
                        D2R_USER32_TEXT_OK)
                        return 2;
                    d2r_store32(mem, A_RECT, (uint32_t)PEN_X, 0);
                    d2r_store32(mem, A_RECT + 4u, (uint32_t)PEN_Y, 0);
                    d2r_store32(mem, A_RECT + 8u, w, 0);
                    d2r_store32(mem, A_RECT + 12u, h, 0);
                    rc = d2r_user32_text_draw_text_a(
                        mem, HDC_BASE, A_STR, -1, A_RECT,
                        D2R_DT_TOP | D2R_DT_LEFT);
                    printf("drawtext\t%u\t%u\t%d\t%016llx\n", fi,
                           (unsigned)(L + 1u), rc,
                           (unsigned long long)fnv1a64(mem2,
                                                       (size_t)w * h));
                    d2r_user32_text_detach(HDC_BASE);
                    free(mem2);
                }
            }
        }
        free(canvas);
        if (openrc == D2R_DC6_OK) d2r_dc6_free(&sheet);
        free(tbuf);
        free(dbuf);
    }

    /* ---- optional shadow probe: parse one extra DC6, report only ---- */
    if (argc == 5) {
        uint8_t *sbuf = slurp(argv[4], &len);
        d2r_dc6 shadow;
        int rc = sbuf ? d2r_dc6_parse(&shadow, sbuf, len)
                      : D2R_DC6_ERR_ARG;
        printf("shadow\t%d\t%s\n", rc,
               sbuf ? d2r_dc6_errstr(rc) : "read failed");
        if (rc == D2R_DC6_OK) d2r_dc6_free(&shadow);
        free(sbuf);
    }
    d2r_user32_text_reset();
    d2r_mem_destroy(mem);
    printf("done\t%u\t%u\n", NFONTS, selected);
    return 0;
}
"""

# REL_DIR must be a literal inside the harness C (no runtime join).
HARNESS_C = HARNESS_C.replace("REL_DIR", '"data/local/font/latin"')


# ------------------------------------------------------------------------ #
# Harness build + drive                                                    #
# ------------------------------------------------------------------------ #

RUNTIME_SRCS = ["tbl", "font_tbl", "dc6", "font_raster", "raster",
                "palette", "address_space", "user32_text_adapters",
                "user32shim", "winshim", "dispatch", "cpu", "pe_image"]

PAIR_FIELDS = ("hdrh", "hdrw", "glyphs", "bad_at", "code_mm",
               "frame_mm", "not_present", "frame_oor", "h_mm",
               "lookup_mm", "cellw", "cellh", "zerow", "misscode",
               "openrc", "badframes", "firstbad")


def make_run_dir() -> Path:
    d = OUTBASE / ("run-%s-%s" % (datetime.now().strftime("%Y%m%d-%H%M%S"),
                                  uuid.uuid4().hex[:8]))
    d.mkdir(parents=True, exist_ok=False)
    return d


def compile_harness(run_dir: Path, cc: str) -> Path:
    exe = run_dir / ("fonts_latin_widen_harness_" + cc)
    cmd = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
           "-pthread", "-I", str(REPO / "runtime/include"),
           "-o", str(exe), str(run_dir / "fonts_latin_widen_harness.c")]
    cmd += [str(REPO / "runtime/src" / (m + ".c")) for m in RUNTIME_SRCS]
    subprocess.run(cmd, check=True, capture_output=True, text=True)
    return exe


def parse_tsv(text: str) -> dict:
    out = {"tbl": None, "sel": [], "pair": {}, "frames": {},
           "probeskip": {}, "probe": {}, "ppm": {}, "drawtext": {},
           "shadow": None, "done": None}
    for line in text.splitlines():
        f = line.split("\t")
        k = f[0]
        if k == "tbl":
            out["tbl"] = {"count": int(f[1]), "active": int(f[2])}
        elif k == "sel":
            out["sel"].append({"L": int(f[1]), "record": int(f[2]),
                               "vlen": int(f[3])})
        elif k == "pair":
            vals = f[2:]
            d = dict(zip(PAIR_FIELDS, (int(v) for v in vals)))
            d["fi"] = int(f[1])
            out["pair"][int(f[1])] = d
        elif k == "frames":
            out["frames"][int(f[1])] = {"decoded": int(f[2]),
                                        "fnv": int(f[3], 16)}
        elif k == "probeskip":
            out["probeskip"][int(f[1])] = int(f[2])
        elif k == "probe":
            out["probe"][(int(f[1]), int(f[2]))] = {
                "file": f[3], "fnv": int(f[4], 16),
                "rgbfnv": int(f[5], 16), "cells": int(f[6]),
                "misses": int(f[7]), "width": int(f[8]),
                "height": int(f[9])}
        elif k == "ppm":
            out["ppm"][(int(f[1]), int(f[2]), f[3])] = {
                "file": f[4], "fnv": int(f[5], 16),
                "rgbfnv": int(f[6], 16), "cells": int(f[7]),
                "misses": int(f[8]), "width": int(f[9]),
                "height": int(f[10])}
        elif k == "drawtext":
            out["drawtext"][(int(f[1]), int(f[2]))] = {
                "rc": int(f[3]), "fnv": int(f[4], 16)}
        elif k == "shadow":
            out["shadow"] = {"rc": int(f[1]), "errstr": f[2]}
        elif k == "done":
            out["done"] = (int(f[1]), int(f[2]))
    return out


def run_harness(exe: Path, outdir: Path, fontdir: Path, tbl: Path,
                shadow: Path | None = None) -> dict:
    outdir.mkdir(parents=True, exist_ok=True)
    cmd = [str(exe), str(outdir), str(fontdir), str(tbl)]
    if shadow is not None:
        cmd.append(str(shadow))
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise AssertionError("harness failed (%d): %s"
                             % (proc.returncode, proc.stderr[-500:]))
    return parse_tsv(proc.stdout)


def pair_paths():
    """[(name, dc6 name, tbl path, dc6 path)] when everything exists."""
    out = []
    for name, dc6, *_rest in FONTS:
        tp = FONT_DIR / REL / (name + ".tbl")
        dp = FONT_DIR / REL / dc6
        if not (tp.exists() and dp.exists()):
            return None
        out.append((name, dc6, tp, dp))
    return out


def staging_ready():
    """(tbl_path, pairs) when the whole staging exists."""
    pairs = pair_paths()
    if pairs is None or not TBL_PATH.exists():
        return None
    return TBL_PATH, pairs


def read_ppm(path: Path):
    """Parse a harness P6 PPM: (w, h, index surface bytearray)."""
    raw = path.read_bytes()
    head = raw.index(b"255\n") + 4
    dims = raw[:head].split(b"\n")
    w, h = (int(v) for v in dims[1].split())
    payload = raw[head:]
    surf = bytearray(w * h)
    for i in range(w * h):
        surf[i] = payload[i * 3]          # grayscale identity palette
    return w, h, surf


# ------------------------------------------------------------------------ #
# Truth-model unit tests (always run; authored fixtures only)              #
# ------------------------------------------------------------------------ #

class TruthModelTest(unittest.TestCase):
    RECS = [(0x41, 3, 4, 1, 1), (0x42, 5, 4, 1, 0), (0x20, 2, 4, 1, 2),
            (0x7E, 0, 4, 1, 3)]          # last: real zero-advance shape
    FRAMES = [
        (2, 2, bytes([1, 2, 0, 4]), 0),          # transparent run
        (3, 2, bytes([5, 6, 7, 8, 9, 10]), 0),   # opaque runs
        (2, 2, bytes([11, 12, 13, 14]), 1),      # flipped orientation
        (2, 1, bytes([21, 22]), 0),              # zero-advance glyph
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
        self.assertEqual(len(data), 12 + 4 * 14)
        for got, want in zip(recs, self.RECS):
            self.assertEqual(got["code"], want[0])
            self.assertEqual(got["width"], want[1])
            self.assertEqual(got["height"], want[2])
            self.assertEqual(got["present"], want[3])
            self.assertEqual(got["frame"], want[4])   # non-identity

    def test_dc6_mini_decoder_orientations_and_runs(self):
        got = decode_dc6(build_dc6(self.FRAMES))
        self.assertEqual([f[:2] for f in got],
                         [(2, 2), (3, 2), (2, 2), (2, 1)])
        self.assertEqual(got[0][2], bytes([1, 2, 0, 4]))
        self.assertEqual(got[1][2], bytes([5, 6, 7, 8, 9, 10]))
        self.assertEqual(got[2][2], bytes([11, 12, 13, 14]))

    def test_dc6_parse_check_finds_overrunning_length(self):
        # frame 1 declares 400 RLE bytes but only ~13 exist there
        data = bytearray(build_dc6([self.FRAMES[0][:3] + (0,),
                                    self.FRAMES[1][:3] + (0,)]))
        ptrs = struct.unpack_from("<2I", data, 24)
        struct.pack_into("<I", data, ptrs[1] + 28, 400)
        self.assertEqual(dc6_parse_check(bytes(data)), 1)
        self.assertEqual(dc6_parse_check(build_dc6(
            [f[:3] + (0,) for f in self.FRAMES])), None)

    def test_compose_overlap_advance_and_transparency(self):
        # Real fonts ship a uniform cell WIDER than the advance, so
        # string surfaces are advance-sized and frames may clip at the
        # right edge; compose must mirror that exactly.  Synthetic: 'A'
        # (advance 3, frame 3x2) then 'B' (advance 5, frame 2x2).
        _, recs = read_font_tbl(build_font_tbl(self.RECS))
        frames = decode_dc6(build_dc6(self.FRAMES))
        by_code = {g["code"]: g for g in recs}
        W = 32
        surf, cells, width, height = compose(by_code, frames,
                                             [0x41, 0x42], W, 16)
        self.assertEqual((cells, width, height), (2, 8, 2))

        def at(x, y):
            return surf[y * W + x]
        self.assertEqual([at(8 + x, 8) for x in range(3)], [5, 6, 7])
        self.assertEqual([at(8 + x, 9) for x in range(3)], [8, 9, 10])
        self.assertEqual([at(11, 8), at(12, 8)], [1, 2])
        self.assertEqual(at(11, 9), SUR_BG)   # index-0: nothing drawn
        self.assertEqual(at(12, 9), 4)
        surf2, c2, w2, h2 = compose(by_code, frames, [0x41, 0x41],
                                    8 + 3 + 1, 16)
        self.assertEqual((c2, w2, h2), (2, 6, 2))
        self.assertEqual(surf2[8 * 12 + 11], 5)          # visible column
        self.assertEqual(surf2[8 * 12 + 12], SUR_BG)     # clipped away
        self.assertEqual(surf2[8 * 12 + 10], 7)          # first frame

    def test_compose_zero_advance_stays_at_pen(self):
        # fontexocet8 really ships zero-advance glyphs: the pen must not
        # move, so the next glyph's frame can overwrite this frame's ink.
        tbl_bytes = build_font_tbl([(0x50, 0, 1, 1, 0), (0x51, 2, 1, 1,
                                                         1)])
        frames = decode_dc6(build_dc6([
            (3, 1, bytes([20, 21, 22]), 0),
            (3, 1, bytes([0, 30, 31]), 0),
        ]))
        by_code = {g["code"]: g for g in read_font_tbl(tbl_bytes)[1]}
        W = 32
        surf, cells, width, height = compose(by_code, frames,
                                             [0x50, 0x51], W, 16)
        self.assertEqual((cells, width, height), (2, 2, 1))  # advance 0+2
        # P drawn at 8..10 (20,21,22); Q drawn at the SAME pen 8 (its
        # frame col0 transparent, then 30@9, 31@10) overwriting P's ink
        self.assertEqual([surf[8 * W + x] for x in range(8, 13)],
                         [20, 30, 31, SUR_BG, SUR_BG])

    def test_compose_real_overlap_overwrites_earlier_ink(self):
        # Two glyphs whose frames genuinely overlap (advance < cell
        # width, the real-font situation): P (advance 1, frame 3x1 =
        # 20,21,22) then Q (advance 2, frame 3x1 = 30,0,31 at pen 9):
        # Q's opaque 30 MUST overwrite P's 21; Q's transparent MUST leave
        # P's 22; Q's 31 lands on background.
        tbl_bytes = build_font_tbl([(0x50, 1, 1, 1, 0), (0x51, 2, 1, 1,
                                                         1)])
        frames = decode_dc6(build_dc6([
            (3, 1, bytes([20, 21, 22]), 0),
            (3, 1, bytes([30, 0, 31]), 0),
        ]))
        by_code = {g["code"]: g for g in read_font_tbl(tbl_bytes)[1]}
        W = 32
        surf, cells, width, height = compose(by_code, frames,
                                             [0x50, 0x51], W, 16)
        self.assertEqual((cells, width, height), (2, 3, 1))
        self.assertEqual([surf[8 * W + x] for x in range(8, 14)],
                         [20, 30, 22, 31, SUR_BG, SUR_BG])

    def test_selection_probes_miss_truth_and_absent_code(self):
        # lengths: 3, 1, 4, 1(dup), 2 -> first of each length 1..4 wins
        data = build_synthetic_tbl([("k0", "abc"), ("k1", "x"),
                                    ("k2", "four"), ("k3", "y!"),
                                    ("k4", "12")])
        sel = select_strings(data)
        self.assertEqual(sorted(sel), [1, 2, 3, 4])
        self.assertEqual(sel[1][1], b"x")
        self.assertEqual(sel[2][1], b"y!")   # k3 precedes k4 in record order
        self.assertEqual(sel[3][1], b"abc")
        self.assertEqual(sel[4][1], b"four")
        self.assertEqual(probes_for(sel),
                         [ord("x"), ord("y"), ord("!"),
                          ord("a"), ord("b"), ord("c"),
                          ord("f"), ord("o"), ord("u"), ord("r")])
        self.assertEqual(miss_truth(b"abcd", "asis"), list(b"abcd"))
        self.assertEqual(miss_truth(b"abcd", "skip"), list(b"abd"))
        self.assertEqual(miss_truth(b"abcd", "stop"), list(b"ab"))
        self.assertEqual(miss_codes(b"abcd"), list(b"ab") + [MISS_CODE]
                         + list(b"d"))
        self.assertEqual(miss_truth(b"x", "skip"), [])   # k == 0 edge
        self.assertEqual(miss_truth(b"x", "stop"), [])
        # the harness's per-font miss code rule
        by = {g["code"]: g for g in read_font_tbl(build_font_tbl(
            self.RECS))[1]}
        self.assertEqual(absent_code(by), MISS_CODE)
        by2 = dict(by)
        by2[MISS_CODE] = by[0x41]        # a font that DOES map 0x100
        self.assertEqual(absent_code(by2), MISS_CODE + 1)


# ------------------------------------------------------------------------ #
# Real-tier tests (SKIP when the lane staging is absent)                   #
# ------------------------------------------------------------------------ #

@unittest.skipUnless(staging_ready() is not None
                     and shutil.which("gcc") is not None,
                     "latin-pair staging absent (explicit staging not "
                     "run): see docs/fleet/FONTS_LATIN_WIDEN.md")
class RealFontsLatinWidenTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.tbl_path, cls.pairs = staging_ready()
        cls.run_dir = make_run_dir()
        (cls.run_dir / "fonts_latin_widen_harness.c").write_text(HARNESS_C)
        cls.exes = {}
        for cc in ("gcc", "clang"):
            if shutil.which(cc) is None:
                continue
            cls.exes[cc] = compile_harness(cls.run_dir, cc)
        # python-side truth: real TBL + all 14 real pairs
        cls.tbl_data = cls.tbl_path.read_bytes()
        cls.selected = select_strings(cls.tbl_data)
        cls.probes = probes_for(cls.selected)
        cls.fonts = {}
        for name, dc6, tpath, dpath in cls.pairs:
            hdr, recs = read_font_tbl(tpath.read_bytes())
            frames = decode_dc6(dpath.read_bytes())
            by_code = {g["code"]: g for g in recs}
            cls.fonts[name] = {"hdr": hdr, "recs": recs,
                               "frames": frames, "by_code": by_code}
        shadow = SHADOW_DC6 if SHADOW_DC6.exists() else None
        cls.shadow_used = shadow
        cls.results = {}
        cls.results["gcc"] = run_harness(cls.exes["gcc"],
                                         cls.run_dir / "out_gcc",
                                         FONT_DIR, cls.tbl_path, shadow)
        cls.results["rerun"] = run_harness(cls.exes["gcc"],
                                           cls.run_dir / "out_gcc2",
                                           FONT_DIR, cls.tbl_path, shadow)
        if "clang" in cls.exes:
            cls.results["clang"] = run_harness(cls.exes["clang"],
                                               cls.run_dir / "out_clang",
                                               FONT_DIR, cls.tbl_path,
                                               shadow)

    # -- selection: real strings, one per length 1..12 --------------------

    def test_01_real_strings_one_per_length(self):
        r = self.results["gcc"]
        self.assertEqual(r["tbl"]["count"], PINNED_TBL_COUNT)
        self.assertEqual(r["done"], (len(FONTS), len(self.selected)))
        self.assertEqual(len(r["sel"]), N_LENGTHS)
        for k, row in enumerate(r["sel"]):
            L = k + 1
            record, val = self.selected[L]
            self.assertEqual(row["L"], L)
            self.assertEqual(row["record"], record, "len %d record" % L)
            self.assertEqual(row["vlen"], len(val), "len %d vlen" % L)
        self.assertEqual(sorted(row["L"] for row in r["sel"]),
                         list(range(1, N_LENGTHS + 1)))

    # -- all 14 pairs enumerated: identity pins + frame pixels ------------

    def test_02_all_14_pairs_identity_and_frames(self):
        self.assertEqual(len(self.results["gcc"]["pair"]), len(FONTS))
        for fi, (name, dc6, hh, hw, cell, zerow, pin) in enumerate(FONTS):
            res = self.results["gcc"]
            font = self.fonts[name]
            self.assertEqual(res["pair"][fi], {
                "fi": fi, "hdrh": hh, "hdrw": hw, "glyphs": 256,
                "bad_at": 0, "code_mm": 0, "frame_mm": 0, "not_present": 0,
                "frame_oor": 0, "h_mm": 0, "lookup_mm": 0,
                "cellw": cell[0], "cellh": cell[1], "zerow": zerow,
                "misscode": MISS_CODE, "openrc": 0, "badframes": 0,
                "firstbad": -1},
                "%s pair scan" % name)
            self.assertEqual(res["probeskip"][fi], 0,
                             "%s probe coverage" % name)
            # python-side truth of the same facts
            self.assertEqual(font["hdr"]["height"], hh,
                             "%s python hdrh" % name)
            self.assertEqual(font["hdr"]["width"], hw,
                             "%s python hdrw" % name)
            fr = res["frames"][fi]
            self.assertEqual(fr["decoded"], 256)
            self.assertEqual(fr["fnv"], frames_fnv(font["frames"]),
                             "%s frames fnv vs python" % name)
            self.assertEqual("%016x" % fr["fnv"], pin,
                             "%s frames fnv vs pin" % name)
            if name in CROSS_LANE_PINS:
                self.assertEqual("%016x" % fr["fnv"],
                                 CROSS_LANE_PINS[name],
                                 "%s vs FONT_REAL_PAIR pin" % name)
            # every string code resolves in every pair (miss-free asis)
            for L, (_record, val) in self.selected.items():
                for b in val:
                    self.assertTrue(
                        resolves(font["by_code"].get(b), 256),
                        "%s code %#x (len %d)" % (name, b, L))

    # -- glyph-level truth: every distinct code renders its own frame ----

    def test_03_probe_pixel_pattern_is_the_dc6_frame(self):
        for fi, (name, _dc6, hh, _hw, _cell, _zw, _pin) in enumerate(FONTS):
            font = self.fonts[name]
            by_code, frames = font["by_code"], font["frames"]
            for k, code in enumerate(self.probes):
                row = self.results["gcc"]["probe"][(fi, k)]
                g = by_code[code]
                fw, fh, px = frames[g["frame"]]
                w, h = PEN_X + fw + MARGIN, PEN_Y + fh + MARGIN
                surf, cells, width, height = compose(by_code, frames,
                                                     [code], w, h)
                msg = "%s probe %d code %#x" % (name, k, code)
                self.assertEqual((row["cells"], row["misses"]),
                                 (1, 0), msg)
                self.assertEqual(row["width"], g["width"],
                                 msg + " advance")
                self.assertEqual(row["height"], fh, msg + " height")
                self.assertEqual(row["fnv"], fnv1a64(bytes(surf)),
                                 msg + " fnv")
                self.assertEqual(row["rgbfnv"],
                                 fnv1a64(bytes(b for i in surf
                                               for b in (i, i, i))),
                                 msg + " rgbfnv")
                # PPM bytes AND the literal pixel-pattern read-back:
                pw, ph, got = read_ppm(self.run_dir / "out_gcc" /
                                       row["file"])
                self.assertEqual((pw, ph), (w, h), msg)
                self.assertEqual(got, surf, msg + " ppm bytes")
                for yy in range(fh):
                    for xx in range(fw):
                        want = px[yy * fw + xx] or SUR_BG
                        self.assertEqual(
                            got[(PEN_Y + yy) * pw + PEN_X + xx], want,
                            "%s probe %d pixel (%d,%d)" % (name, k, xx,
                                                           yy))
                # outside the frame cell: untouched background
                for yy in list(range(PEN_Y)) + \
                        list(range(PEN_Y + fh, ph)):
                    self.assertTrue(all(v == SUR_BG
                                        for v in got[yy * pw:(yy + 1) * pw]),
                                    msg + " row %d outside" % yy)

    # -- full-string renders: cell-exact vs sequential compose -----------

    def _variants_of(self, val: bytes):
        for variant in ("asis", "skip", "stop"):
            if variant == "asis":
                codes = list(val)
            else:
                codes = miss_codes(val)
            truth = miss_truth(val, variant)
            yield variant, codes, truth

    def test_04_string_render_cell_exact_ppm_and_fnv(self):
        for fi, (name, _dc6, _hh, _hw, _cell, _zw, _pin) in enumerate(FONTS):
            font = self.fonts[name]
            by_code, frames = font["by_code"], font["frames"]
            for L in sorted(self.selected):
                _record, val = self.selected[L]
                for variant, codes, truth in self._variants_of(val):
                    row = self.results["gcc"]["ppm"][(fi, L, variant)]
                    surf, cells, width, height = compose_fitted(
                        by_code, frames, truth)
                    msg = "%s len %d %s" % (name, L, variant)
                    self.assertEqual(row["fnv"], fnv1a64(bytes(surf)),
                                     msg + " fnv")
                    self.assertEqual(
                        row["rgbfnv"],
                        fnv1a64(bytes(b for i in surf
                                      for b in (i, i, i))),
                        msg + " rgbfnv")
                    self.assertEqual(row["cells"], len(truth),
                                     msg + " cells")
                    self.assertEqual(row["width"], width, msg + " width")
                    self.assertEqual(row["height"], height,
                                     msg + " height")
                    self.assertEqual(row["misses"],
                                     0 if variant == "asis" else 1,
                                     msg + " misses")
                    ppm = (self.run_dir / "out_gcc" /
                           row["file"]).read_bytes()
                    self.assertEqual(
                        ppm, ppm_bytes(surf, PEN_X + width + MARGIN,
                                       PEN_Y + height + MARGIN),
                        msg + " ppm")

    def test_05_miss_fallback_skip_and_stop(self):
        # Real-font miss: 0x100 has no record in any of the 14 pairs.
        # SKIP -> pixels/width == miss-deleted; STOP -> prefix only.
        for fi, (name, _dc6, _hh, _hw, _cell, _zw, _pin) in enumerate(FONTS):
            font = self.fonts[name]
            by_code, frames = font["by_code"], font["frames"]
            for L in sorted(self.selected):
                _record, val = self.selected[L]
                asis = self.results["gcc"]["ppm"][(fi, L, "asis")]
                skip = self.results["gcc"]["ppm"][(fi, L, "skip")]
                stop = self.results["gcc"]["ppm"][(fi, L, "stop")]
                k = len(val) // 2
                self.assertEqual(asis["misses"], 0)
                self.assertEqual(asis["cells"], len(val))
                self.assertEqual(skip["misses"], 1)
                self.assertEqual(skip["cells"], len(val) - 1)
                del_surf, del_cells, del_w, del_h = compose_fitted(
                    by_code, frames, miss_truth(val, "skip"))
                self.assertEqual(skip["fnv"], fnv1a64(bytes(del_surf)),
                                 "%s len %d skip fnv" % (name, L))
                self.assertEqual((skip["width"], skip["height"],
                                  skip["cells"]),
                                 (del_w, del_h, del_cells))
                pre_surf, pre_cells, pre_w, pre_h = compose_fitted(
                    by_code, frames, miss_truth(val, "stop"))
                self.assertEqual(stop["misses"], 1)
                self.assertEqual((stop["cells"], stop["width"],
                                  stop["height"]),
                                 (pre_cells, pre_w, pre_h))
                self.assertEqual(stop["fnv"], fnv1a64(bytes(pre_surf)),
                                 "%s len %d stop fnv" % (name, L))
                if k == 0:   # len-1 edge: both variants render nothing
                    self.assertEqual(skip["cells"], 0)
                    self.assertEqual(stop["cells"], 0)

    # -- the user32 DrawTextA body agrees with font_raster ---------------

    def test_06_drawtext_body_fnv_identical(self):
        for fi, (name, _dc6, hh, _hw, _cell, _zw, _pin) in enumerate(FONTS):
            for L in sorted(self.selected):
                asis = self.results["gcc"]["ppm"][(fi, L, "asis")]
                dt = self.results["gcc"]["drawtext"][(fi, L)]
                self.assertEqual(dt["rc"], hh,
                                 "%s len %d DrawTextA rc == header line "
                                 "advance" % (name, L))
                self.assertEqual(dt["fnv"], asis["fnv"],
                                 "%s len %d DrawTextA fnv" % (name, L))

    # -- the corrupt patch_d2 shadow copy is rejected, named --------------

    @unittest.skipUnless(SHADOW_DC6.exists(),
                         "patch_d2 shadow copy not staged")
    def test_07_patch_shadow_rejected_truncated(self):
        import hashlib
        self.assertEqual(
            hashlib.sha256(SHADOW_DC6.read_bytes()).hexdigest(),
            SHADOW_SHA256)
        row = self.results["gcc"]["shadow"]
        self.assertIsNotNone(row)
        self.assertNotEqual(row["rc"], 0)        # parse REJECTED it
        self.assertEqual(row["errstr"], "truncated dc6")
        # the python mini-check names the same frame: 178
        self.assertEqual(dc6_parse_check(SHADOW_DC6.read_bytes()), 178)

    # -- determinism: reruns + both compilers -----------------------------

    def test_08_stable_across_reruns_and_compilers(self):
        r1 = self.results["gcc"]
        self.assertEqual(r1, self.results["rerun"], "gcc rerun")
        if "clang" not in self.results:
            return
        self.assertEqual(r1, self.results["clang"], "clang")
        # PPM artifacts byte-identical across compilers too
        for key, row in r1["ppm"].items():
            a = (self.run_dir / "out_gcc" / row["file"]).read_bytes()
            b = (self.run_dir / "out_clang" / row["file"]).read_bytes()
            self.assertEqual(a, b, "ppm %s" % (key,))
        for key, row in r1["probe"].items():
            a = (self.run_dir / "out_gcc" / row["file"]).read_bytes()
            b = (self.run_dir / "out_clang" / row["file"]).read_bytes()
            self.assertEqual(a, b, "probe ppm %s" % (key,))

    @classmethod
    def tearDownClass(cls):
        # plain-text evidence summary under build/ (no game bytes:
        # record numbers, lengths, metrics, hashes only)
        r = cls.results["gcc"]
        lines = ["# glm2-fonts-latin-widen evidence summary", ""]
        lines.append("table %s count=%d strings=%d probes=%d pairs=%d"
                     % (cls.tbl_path.name, r["tbl"]["count"],
                        len(cls.selected), len(cls.probes), len(FONTS)))
        for row in r["sel"]:
            lines.append("  sel L=%d record=%d vlen=%d"
                         % (row["L"], row["record"], row["vlen"]))
        lines.append("")
        lines.append("per-pair verdict table (PASS = open+decode+"
                     "identity+probes+strings+drawtext all exact)")
        lines.append("pair                    hdrh cell    advance-run "
                     "zerow miss  verdict")
        n_pass = 0
        for fi, (name, _dc6, hh, _hw, cell, zerow, pin) in enumerate(FONTS):
            p = r["pair"][fi]
            probes_ok = all(
                (fi, k) in r["probe"] for k in range(len(cls.probes)))
            strings_ok = all((fi, L, v) in r["ppm"]
                             for L in sorted(cls.selected)
                             for v in ("asis", "skip", "stop"))
            dt_ok = all((fi, L) in r["drawtext"]
                        and r["drawtext"][(fi, L)]["rc"] == hh
                        and r["drawtext"][(fi, L)]["fnv"] ==
                        r["ppm"][(fi, L, "asis")]["fnv"]
                        for L in sorted(cls.selected))
            ok = (p["openrc"] == 0 and p["badframes"] == 0
                  and r["frames"][fi]["decoded"] == 256
                  and "%016x" % r["frames"][fi]["fnv"] == pin
                  and probes_ok and strings_ok and dt_ok)
            n_pass += ok
            lines.append("%-22s %4d %3dx%-3d %016x %5d %#5x  %s"
                         % (name, hh, cell[0], cell[1],
                            r["frames"][fi]["fnv"], zerow,
                            p["misscode"], "PASS" if ok else "FAIL"))
        lines.append("")
        lines.append("verdict: %d/%d pairs PASS"
                     % (n_pass, len(FONTS)))
        if cls.shadow_used is not None:
            lines.append("shadow patch_d2 ReallyTheLastSucker.dc6: "
                         "parse rc=%d (%s) -- corrupt frame-178 length"
                         % (r["shadow"]["rc"], r["shadow"]["errstr"]))
        lines.append("")
        lines.append("string renders (record/len -> asis fnv | skip | "
                     "stop) per pair in the TSV; drawtext == asis on "
                     "all rows")
        (cls.run_dir / "evidence.txt").write_text("\n".join(lines) + "\n")
        print("fonts-latin-widen: artifacts in %s" % cls.run_dir)


if __name__ == "__main__":
    unittest.main(verbosity=2)
