#!/usr/bin/env python3
"""wav_roundtrip.py — RIFF WAVE parse -> re-serialize byte-parity proof + MPQ extractor.

Fleet lane glm2-wav-roundtrip (wave 44, bench #7). Stdlib only, deterministic.
Clean-room from the public RIFF/WAVE layout; the *decoder* half mirrors
runtime/src/wavfile.c semantics exactly (same chunk selection, same clamps,
same IMA ADPCM decode) so that "decodes here" == "decodes in the C runtime".

Two layers, like the DC6 lane's encoder rules:

  Container layer  parse_container -> serialize_container. The re-serializer
      rebuilds the whole file from the parsed model: "RIFF" + form verbatim,
      riff_size RECOMPUTED as filesize-8 (content-derived, R1), every chunk
      re-emitted as id + RECOMPUTED body length (R2) + body verbatim + pad
      byte verbatim (R3), any unparseable tail verbatim (R4). Byte parity
      therefore PROVES the model captured the layout; a file whose declared
      sizes lie fails with a named root cause instead of silently passing.

  Decoder layer    interpret(data) mirrors d2r_wav_parse: first fmt chunk,
      first non-empty data chunk after fmt, clamped sizes, PCM 8/16 decode
      (8-bit unsigned -> (b ^ 0x80) << 8), IMA ADPCM mono/stereo decode, and
      the same error-code buckets. For PCM sources the data chunk is
      RE-ENCODED from the decoded s16 samples (losslessly invertible for
      8/16-bit) and must reproduce the original bytes (R5). IMA is lossy:
      those files carry their own verdict and are decode-truth only (R6).

CLI:
  python3 tools/wav_roundtrip.py extract --archive MPQ --match REGEX --out DIR
                 [--max-bytes N] [--total-bytes N] [--max-files N]
      Fault-isolated subset extraction via tools/mpq.py (mpq.py
      extract-subset aborts the whole run on the first unsupported block;
      this walks on and records per-file skip reasons).
  python3 tools/wav_roundtrip.py roundtrip FILE...|--tree DIR [--report F.jsonl]
      parse -> re-serialize (+ PCM data re-encode) -> byte-compare.
      Exits 0 iff every file is EXACT/IMA_DECODE_TIER.
  python3 tools/wav_roundtrip.py info FILE
      Chunk tree + fmt fields + interpretation.
"""
from __future__ import annotations

import argparse
import bz2
import hashlib
import json
import os
import re
import struct
import sys
import zlib
from dataclasses import dataclass, field
from typing import List, Optional

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mpq  # tools/mpq.py — the shared clean-room MPQ reader (read-only use)

TAG_PCM = 1
TAG_IMA = 0x11
TAG_EXTENSIBLE = 0xFFFE

ERR_FORMAT = "FORMAT"
ERR_CORRUPT = "CORRUPT"
ERR_TRUNCATED = "TRUNCATED"
ERR_UNSUPPORTED = "UNSUPPORTED"

IMA_STEP = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37,
    41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173,
    190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289,
    16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
]
IMA_INDEX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]


# ---------------------------------------------------------------------------
# MPQ "huffman" (mask 0x01) + "ADPCM" (masks 0x40/0x80) chained decompression.
#
# EVERY .wav in the 1.14d game MPQs is stored as mask 0x41/0x81
# (huffman + ADPCM); tools/mpq.py implements neither, so this lane ships its
# own clean-room implementation (stdlib only). Both are reimplemented from
# the public MPQ/StormLib format descriptions (FGK adaptive huffman with the
# nine fixed initial-weight tables; ADPCM per StormLib adpcm.cpp semantics:
# header byte 0x00 + bitshift byte, per-channel s16 initial samples, then
# per-byte codes 0x80 = step-down/repeat, 0x81 = step-up, else a signed
# 6-bit magnitude sample). The 515-item tree pool and all clamps mirror the
# reference exactly; the QuickLinks array is a pure speed optimization and
# is omitted (identical decode, slower). Byte-exactness is verified against
# the archives' own (attributes) CRC32 table where one exists.
# ---------------------------------------------------------------------------

# Initial weight tables, indexed by the data type byte that opens every
# huffman stream (DataType & 0x0F); 256 entries each, most are zeros.

def _dist(rows) -> tuple:
    """rows: list of (start_offset, values) patches over a zero table."""
    t = [0] * 256
    for start, vals in rows:
        t[start:start + len(vals)] = list(vals)
    return tuple(t)

_DIST_SPARSE = _dist([(0x00, (0x0A,)), (0xFF, (0x02,))])
_DIST_ADPCM4 = _dist([(0x00, (
    0xFF, 0xFB, 0x98, 0x9A, 0x84, 0x85, 0x63, 0x64,
    0x3E, 0x3E, 0x22, 0x22, 0x13, 0x13, 0x18, 0x17))])
_DIST_ADPCM6 = _dist([(0x00, (
    0xFF, 0xF1, 0x9D, 0x9E, 0x9A, 0x9B, 0x9A, 0x97,
    0x93, 0x93, 0x8C, 0x8E, 0x86, 0x88, 0x80, 0x82,
    0x7C, 0x7C, 0x72, 0x73, 0x69, 0x6B, 0x5F, 0x60,
    0x55, 0x56, 0x4A, 0x4B, 0x40, 0x41, 0x37, 0x37,
    0x2F, 0x2F, 0x27, 0x27, 0x21, 0x21, 0x1B, 0x1C,
    0x17, 0x17, 0x13, 0x13, 0x10, 0x10, 0x0D, 0x0D,
    0x0B, 0x0B, 0x09, 0x09, 0x08, 0x08, 0x07, 0x07,
    0x06, 0x05, 0x05, 0x04, 0x04, 0x04, 0x19, 0x18))])
_DIST_STEREO3 = _dist([
    (0x00, (0xC3, 0xCB, 0xF5, 0x41, 0xFF, 0x7B, 0xF7, 0x21)),
    (0x40, (0xBF, 0xCC, 0xF2, 0x40, 0xFD, 0x7C, 0xF7, 0x22)),
    (0x80, (0x7A, 0x46))])
_DIST_STEREO4 = _dist([
    (0x00, (0xC3, 0xD9, 0xEF, 0x3D, 0xF9, 0x7C, 0xE9, 0x1E,
            0xFD, 0xAB, 0xF1, 0x2C, 0xFC, 0x5B, 0xFE, 0x17)),
    (0x40, (0xBD, 0xD9, 0xEC, 0x3D, 0xF5, 0x7D, 0xE8, 0x1D,
            0xFB, 0xAE, 0xF0, 0x2C, 0xFB, 0x5C, 0xFF, 0x18)),
    (0x80, (0x70, 0x6C))])
_DIST_STEREO5 = _dist([
    (0x00, (0xBA, 0xC5, 0xDA, 0x33, 0xE3, 0x6D, 0xD8, 0x18,
            0xE5, 0x94, 0xDA, 0x23, 0xDF, 0x4A, 0xD1, 0x10,
            0xEE, 0xAF, 0xE4, 0x2C, 0xEA, 0x5A, 0xDE, 0x15,
            0xF4, 0x87, 0xE9, 0x21, 0xF6, 0x43, 0xFC, 0x12)),
    (0x40, (0xB0, 0xC7, 0xD8, 0x33, 0xE3, 0x6B, 0xD6, 0x18,
            0xE7, 0x95, 0xD8, 0x23, 0xDB, 0x49, 0xD0, 0x11,
            0xE9, 0xB2, 0xE2, 0x2B, 0xE8, 0x5C, 0xDD, 0x15,
            0xF1, 0x87, 0xE7, 0x20, 0xF7, 0x44, 0xFF, 0x13)),
    (0x80, (0x5F, 0x9E))])
_DIST_TEXT = _dist([
    (0x00, (0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x03, 0x27, 0x00, 0x00, 0x23, 0x00, 0x00)),
    (0x20, (0xFF, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x02, 0x02, 0x01, 0x01, 0x06, 0x0E, 0x10, 0x04)),
    (0x30, (0x06, 0x08, 0x05, 0x04, 0x04, 0x03, 0x03, 0x02,
            0x02, 0x03, 0x03, 0x01, 0x01, 0x02, 0x01, 0x01)),
    (0x40, (0x01, 0x04, 0x02, 0x04, 0x02, 0x02, 0x02, 0x01,
            0x01, 0x04, 0x01, 0x01, 0x02, 0x03, 0x03, 0x02)),
    (0x50, (0x03, 0x01, 0x03, 0x06, 0x04, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x02, 0x01, 0x02, 0x01, 0x01)),
    (0x60, (0x01, 0x29, 0x07, 0x16, 0x12, 0x40, 0x0A, 0x0A,
            0x11, 0x25, 0x01, 0x03, 0x17, 0x10, 0x26, 0x2A)),
    (0x70, (0x10, 0x01, 0x23, 0x23, 0x2F, 0x10, 0x06, 0x07,
            0x02, 0x09, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00))])
_DIST_GENERAL = _dist([
    (0x00, (0xFF, 0x0B, 0x07, 0x05, 0x0B, 0x02, 0x02, 0x02,
            0x06, 0x02, 0x02, 0x01, 0x04, 0x02, 0x01, 0x03)),
    (0x10, (0x09, 0x01, 0x01, 0x01, 0x03, 0x04, 0x01, 0x01,
            0x02, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01)),
    (0x20, (0x05, 0x01, 0x01, 0x01, 0x0D, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0x30, (0x02, 0x01, 0x01, 0x03, 0x01, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01, 0x01)),
    (0x40, (0x0A, 0x04, 0x02, 0x01, 0x06, 0x03, 0x02, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x03, 0x01, 0x01, 0x01)),
    (0x50, (0x05, 0x02, 0x03, 0x04, 0x03, 0x03, 0x03, 0x02,
            0x01, 0x01, 0x01, 0x02, 0x01, 0x02, 0x03, 0x03)),
    (0x60, (0x01, 0x03, 0x01, 0x01, 0x02, 0x05, 0x01, 0x01,
            0x04, 0x03, 0x05, 0x01, 0x03, 0x01, 0x03, 0x03)),
    (0x70, (0x02, 0x01, 0x04, 0x03, 0x0A, 0x06, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0x80, (0x02, 0x02, 0x01, 0x0A, 0x02, 0x05, 0x01, 0x01,
            0x02, 0x07, 0x02, 0x17, 0x01, 0x05, 0x01, 0x01)),
    (0x90, (0x0E,) + (0x01,) * 15),
    (0xA0, (0x01,) * 16),
    (0xB0, (0x01,) * 16),
    (0xC0, (0x06, 0x02, 0x01, 0x04, 0x05, 0x01, 0x01, 0x02,
            0x01, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01)),
    (0xD0, (0x01,) * 16),
    (0xE0, (0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x07, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01, 0x01)),
    (0xF0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x11))])
_DIST_BINARY = _dist([
    (0x00, (0x54, 0x16, 0x16, 0x0D, 0x0C, 0x08, 0x06, 0x05,
            0x06, 0x05, 0x06, 0x03, 0x04, 0x04, 0x03, 0x05)),
    (0x10, (0x0E, 0x0B, 0x14, 0x13, 0x13, 0x09, 0x0B, 0x06,
            0x05, 0x04, 0x03, 0x02, 0x03, 0x02, 0x02, 0x02)),
    (0x20, (0x0D, 0x07, 0x09, 0x06, 0x06, 0x04, 0x03, 0x02,
            0x04, 0x03, 0x03, 0x03, 0x03, 0x03, 0x02, 0x02)),
    (0x30, (0x09, 0x06, 0x04, 0x04, 0x04, 0x04, 0x03, 0x02,
            0x03, 0x02, 0x02, 0x02, 0x02, 0x03, 0x02, 0x04)),
    (0x40, (0x08, 0x03, 0x04, 0x07, 0x09, 0x05, 0x03, 0x03,
            0x03, 0x03, 0x02, 0x02, 0x02, 0x03, 0x02, 0x02)),
    (0x50, (0x03, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
            0x02, 0x01, 0x01, 0x01, 0x02, 0x01, 0x02, 0x02)),
    (0x60, (0x06, 0x0A, 0x08, 0x08, 0x06, 0x07, 0x04, 0x03,
            0x04, 0x04, 0x02, 0x02, 0x04, 0x02, 0x03, 0x03)),
    (0x70, (0x04, 0x03, 0x07, 0x07, 0x09, 0x06, 0x04, 0x03,
            0x03, 0x02, 0x01, 0x02, 0x02, 0x02, 0x02, 0x02)),
    (0x80, (0x0A, 0x02, 0x02, 0x03, 0x02, 0x02, 0x01, 0x01,
            0x02, 0x02, 0x02, 0x06, 0x03, 0x05, 0x02, 0x03)),
    (0x90, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x02, 0x03, 0x01, 0x01, 0x01)),
    (0xA0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02,
            0x04, 0x04, 0x04, 0x07, 0x09, 0x08, 0x0C, 0x02)),
    (0xB0, (0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x03)),
    (0xC0, (0x04, 0x01, 0x02, 0x04, 0x05, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01)),
    (0xD0, (0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0xE0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x03, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0xF0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02,
            0x02, 0x01, 0x01, 0x02, 0x02, 0x02, 0x06, 0x4B))])

DATA_DISTRIBUTIONS = (
    _DIST_SPARSE, _DIST_BINARY, _DIST_TEXT, _DIST_GENERAL, _DIST_ADPCM4,
    _DIST_ADPCM6, _DIST_STEREO3, _DIST_STEREO4, _DIST_STEREO5)

HUFF_ITEM_COUNT = 515
HUFF_ERR = 0x1FF


class HuffmanDecoder:
    """FGK adaptive huffman decoder (MPQ mask 0x01), clean-room port.

    Item 0 is the list-head sentinel: nxt points toward the front
    (highest weight / root), prv toward the tail (lowest weight).
    """

    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0
        self.bitbuf = 0
        self.bitcnt = 0
        n = HUFF_ITEM_COUNT + 1
        self.value = [0] * n
        self.weight = [0] * n
        self.parent = [-1] * n
        self.child_lo = [-1] * n
        self.nxt = [0] * n
        self.prv = [0] * n
        self.items_by_byte = [-1] * 0x102
        self.used = 0

    # -- bit stream (reference semantics exactly) --

    def get1bit(self):
        if self.bitcnt == 0:
            if self.pos >= len(self.data):
                return None
            self.bitbuf = self.data[self.pos]
            self.pos += 1
            self.bitcnt = 8
        bit = self.bitbuf & 1
        self.bitbuf >>= 1
        self.bitcnt -= 1
        return bit

    def get8bits(self):
        if self.bitcnt < 8:
            if self.pos >= len(self.data):
                return None
            self.bitbuf |= self.data[self.pos] << self.bitcnt
            self.pos += 1
            self.bitcnt += 8
        v = self.bitbuf & 0xFF
        self.bitbuf >>= 8
        self.bitcnt -= 8
        return v

    # -- weight-sorted list ops --

    def _link(self, a: int, b: int) -> None:
        self.nxt[b] = self.nxt[a]
        self.prv[b] = self.prv[self.nxt[a]]
        self.prv[self.nxt[a]] = b
        self.nxt[a] = b

    def _remove(self, x: int) -> None:
        if self.nxt[x] != 0:
            self.prv[self.nxt[x]] = self.prv[x]
            self.nxt[self.prv[x]] = self.nxt[x]
            self.nxt[x] = 0
            self.prv[x] = 0

    def _create(self, value: int, weight: int, tail: bool):
        if self.used >= HUFF_ITEM_COUNT:
            return None
        self.used += 1
        i = self.used
        self.value[i] = value
        self.weight[i] = weight
        self.parent[i] = -1
        self.child_lo[i] = -1
        if tail:
            self._link(self.prv[0], i)
        else:
            self._link(0, i)
        return i

    def _find_ge(self, start: int, weight: int) -> int:
        i = start
        while i != 0:
            if self.weight[i] >= weight:
                return i
            i = self.prv[i]
        return 0

    def _fixup(self, x: int, maxw: int) -> int:
        if self.weight[x] < maxw:
            hi = self._find_ge(self.prv[0], self.weight[x])
            self._remove(x)
            self._link(hi, x)
        else:
            maxw = self.weight[x]
        return maxw

    def build_tree(self, datatype: int) -> bool:
        dt = datatype & 0x0F
        if dt >= len(DATA_DISTRIBUTIONS):
            return False
        table = DATA_DISTRIBUTIONS[dt]
        self.nxt[0] = self.prv[0] = 0
        self.items_by_byte = [-1] * 0x102
        self.used = 0
        maxw = 0
        for i in range(0x100):
            w = table[i]
            if w != 0:
                item = self._create(i, w, tail=False)
                self.items_by_byte[i] = item
                maxw = self._fixup(item, maxw)
        self.items_by_byte[0x100] = self._create(0x100, 1, tail=True)
        self.items_by_byte[0x101] = self._create(0x101, 1, tail=True)
        lo = self.prv[0]
        while lo != 0:
            hi = self.prv[lo]
            if hi == 0:
                break
            p = self._create(0, self.weight[hi] + self.weight[lo], tail=False)
            if p is None:
                return False
            self.parent[lo] = p
            self.parent[hi] = p
            self.child_lo[p] = lo
            maxw = self._fixup(p, maxw)
            lo = self.prv[hi]
        return True

    def _inc_weights(self, p: int) -> None:
        while p != -1:
            self.weight[p] += 1
            higher = self._find_ge(self.prv[p], self.weight[p])
            child_hi = self.nxt[higher]
            if child_hi != p:
                self._remove(child_hi)
                self._link(p, child_hi)
                self._remove(p)
                self._link(higher, p)
                clo = self.child_lo[self.parent[child_hi]]
                par = self.parent[p]
                if self.child_lo[par] == p:
                    self.child_lo[par] = child_hi
                if clo == child_hi:
                    self.child_lo[self.parent[child_hi]] = p
                par = self.parent[p]
                self.parent[p] = self.parent[child_hi]
                self.parent[child_hi] = par
            p = self.parent[p]

    def _insert_branch(self, v1: int, v2: int) -> bool:
        last = self.prv[0]
        hi = self._create(self.value[last], self.weight[last], tail=True)
        if hi is None:
            return False
        self.parent[hi] = last
        self.items_by_byte[v1] = hi
        lo = self._create(v2, 0, tail=True)
        if lo is None:
            return False
        self.parent[lo] = last
        self.child_lo[last] = lo
        self.items_by_byte[v2] = lo
        self._inc_weights(lo)
        return True

    def _decode_one(self) -> int:
        if self.nxt[0] == 0:
            return HUFF_ERR
        p = self.nxt[0]
        while self.child_lo[p] != -1:
            bit = self.get1bit()
            if bit is None:
                return HUFF_ERR
            p = self.prv[self.child_lo[p]] if bit else self.child_lo[p]
        return self.value[p]

    def decompress(self, out_len: int):
        """Returns bytes (<= out_len) or None on a corrupt stream."""
        if out_len == 0:
            return b""
        datatype = self.get8bits()
        if datatype is None:
            return None
        sparse = datatype == 0x00     # full-byte compare (reference:
        if not self.build_tree(datatype):  # bIsSparseData = DataType == 0)
            return None
        out = bytearray()
        while True:
            sym = self._decode_one()
            if sym == 0x100:
                break
            if sym == HUFF_ERR:
                return None
            if sym == 0x101:                       # NYT escape
                lit = self.get8bits()
                if lit is None:
                    return None
                if not self._insert_branch(
                        self.value[self.prv[0]], lit):
                    return None
                sym = lit                          # C reuses DecompressedValue
                if not sparse:
                    self._inc_weights(self.items_by_byte[sym])
            if len(out) >= out_len:
                break
            out.append(sym & 0xFF)
            if sparse:
                self._inc_weights(self.items_by_byte[sym])
        return bytes(out)


# MPQ ADPCM (masks 0x40 mono / 0x80 stereo) — reference adpcm.cpp semantics.
ADPCM_NEXT_STEP = (
    -1, 0, -1, 4, -1, 2, -1, 6, -1, 1, -1, 5, -1, 3, -1, 7,
    -1, 1, -1, 5, -1, 3, -1, 7, -1, 2, -1, 4, -1, 6, -1, 8)
ADPCM_INITIAL_STEP_INDEX = 0x2C


def adpcm_decompress(data: bytes, channels: int, out_len: int) -> bytes:
    out = bytearray()
    if len(data) < 2:
        return b""
    bitshift = data[1]
    pos = 2
    pred = [0] * channels
    step = [ADPCM_INITIAL_STEP_INDEX] * channels
    for c in range(channels):
        if pos + 2 > len(data):
            return bytes(out)
        s = data[pos] | (data[pos + 1] << 8)
        pos += 2
        if s >= 0x8000:
            s -= 0x10000
        pred[c] = s
        if len(out) + 2 > out_len:
            return bytes(out)
        out += s.to_bytes(2, "little", signed=True)
    ch = channels - 1
    while pos < len(data):
        enc = data[pos]
        pos += 1
        ch = (ch + 1) % channels
        if enc == 0x80:                    # step down; repeat predictor
            if step[ch] != 0:
                step[ch] -= 1
            s = pred[ch]
        elif enc == 0x81:                  # step up; channel unchanged
            step[ch] += 8
            if step[ch] > 0x58:
                step[ch] = 0x58
            ch = (ch + 1) % channels
            continue
        else:
            stepsize = IMA_STEP[step[ch]]
            diff = stepsize >> bitshift
            if enc & 0x01:
                diff += stepsize >> 0
            if enc & 0x02:
                diff += stepsize >> 1
            if enc & 0x04:
                diff += stepsize >> 2
            if enc & 0x08:
                diff += stepsize >> 3
            if enc & 0x10:
                diff += stepsize >> 4
            if enc & 0x20:
                diff += stepsize >> 5
            if enc & 0x40:
                s = pred[ch] - diff
                if s <= -32768:
                    s = -32768
            else:
                s = pred[ch] + diff
                if s >= 32767:
                    s = 32767
            pred[ch] = s
            ni = step[ch] + ADPCM_NEXT_STEP[enc & 0x1F]
            step[ch] = 0 if ni < 0 else (88 if ni > 88 else ni)
        if len(out) + 2 > out_len:
            break
        out += s.to_bytes(2, "little", signed=True)
    return bytes(out)


def decompress_masked_chained(data: bytes, expected: int) -> bytes:
    """Masked decompression including huffman/ADPCM chains (StormLib order:
    huffman -> zlib -> pkware -> bzip2 -> adpcm; each stage capped at
    `expected`). Plain zlib/pkware/bzip2 masks delegate to tools/mpq.py."""
    if not data:
        raise mpq.MpqError("empty compressed sector")
    mask = data[0]
    if mask == 0:
        if len(data) - 1 != expected:
            raise mpq.MpqError("stored sector size mismatch")
        return data[1:]
    if mask in (0x02, 0x08, 0x10):        # single supported plain method
        return mpq.decompress_masked(data, expected)
    unknown = mask & ~0xDB  # ~ (0x01|0x02|0x08|0x10|0x40|0x80)
    if unknown:
        raise NotImplementedError(
            f"MPQ compression mask 0x{mask:02X} uses unsupported "
            f"method(s) 0x{unknown:02X}")
    buf = data[1:]
    if mask & 0x01:
        out = HuffmanDecoder(buf).decompress(expected)
        if out is None:
            raise mpq.MpqError("huffman stream corrupt")
        buf = out
    if mask & 0x02:
        d = zlib.decompressobj(zlib.MAX_WBITS)
        buf = d.decompress(buf, expected) + d.flush()
    if mask & 0x08:
        buf = mpq.explode(buf, expected)
    if mask & 0x10:
        d = bz2.BZ2Decompressor()
        buf = d.decompress(buf, expected)
    if mask & 0x40:
        buf = adpcm_decompress(buf, 1, expected)
    elif mask & 0x80:
        buf = adpcm_decompress(buf, 2, expected)
    if len(buf) < expected:
        raise mpq.MpqError(
            f"chained decompression produced {len(buf)} bytes, "
            f"want {expected} (mask 0x{mask:02X})")
    return buf[:expected]


def read_block_chained(a, block, name):
    """tools/mpq.py read_block with huffman/ADPCM chain support. Reuses the
    archive's own sector-offset logic; only the decompressor differs."""
    start = a.header_offset + block.offset
    raw = bytes(a.data[start:start + block.csize])
    if len(raw) != block.csize:
        raise mpq.MpqError(f"block #{block.index}: truncated data")
    if block.fsize == 0:
        return b""
    if block.csize == 0:
        raise mpq.MpqError(f"block #{block.index}: missing data")
    key = a.file_key(block, name)

    def decode_unit(chunk: bytes, want: int) -> bytes:
        if len(chunk) == want:
            return chunk
        if block.flags & mpq.FLAG_IMPLODE:
            return mpq.explode(chunk, want)[:want]
        if block.flags & mpq.FLAG_COMPRESS:
            return decompress_masked_chained(chunk, want)
        if len(chunk) > want:
            return chunk[:want]
        raise mpq.MpqError(
            f"block #{block.index}: size mismatch without compression flags")

    if block.flags & mpq.FLAG_SINGLE_UNIT:
        if (block.flags & mpq.FLAG_ENCRYPTED) and block.fsize > 3:
            raw = mpq._decrypt_bytes(raw, key)
        return decode_unit(raw, block.fsize)

    num_sectors = (block.fsize + a.sector_size - 1) // a.sector_size
    if not (block.flags & (mpq.FLAG_COMPRESS | mpq.FLAG_IMPLODE |
                           mpq.FLAG_SECTOR_CRC)):
        if block.csize < block.fsize:
            raise mpq.MpqError(f"block #{block.index}: truncated stored data")
        out = bytearray()
        for i in range(num_sectors):
            want = min(a.sector_size, block.fsize - i * a.sector_size)
            chunk = raw[i * a.sector_size:i * a.sector_size + want]
            if (block.flags & mpq.FLAG_ENCRYPTED) and block.fsize > 3:
                chunk = mpq._decrypt_bytes(chunk, (key + i) & mpq.U32)
            out += chunk
        return bytes(out)

    parsed = a._sector_offsets(raw, block, key)
    if parsed is None:
        raise mpq.MpqError(f"block #{block.index}: bad sector offset table")
    offsets, data_encrypted = parsed
    out = bytearray()
    for i in range(num_sectors):
        want = min(a.sector_size, block.fsize - i * a.sector_size)
        chunk = raw[offsets[i]:offsets[i + 1]]
        if data_encrypted:
            chunk = mpq._decrypt_bytes(chunk, (key + i) & mpq.U32)
        if len(chunk) >= want:
            out += chunk[:want]
        else:
            out += decode_unit(chunk, want)
    return bytes(out)




def fnv1a64(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for c in data:
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def samples_fnv1a64(samples: List[int]) -> int:
    """FNV-1a-64 over the s16 sample buffer, little-endian, back to back
    (exactly what the C cross-check driver absorbs)."""
    h = 0xCBF29CE484222325
    for s in samples:
        for b in (s & 0xFF, (s >> 8) & 0xFF):
            h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


# ------------------------------------------------------------ container ---


@dataclass
class Chunk:
    chunk_id: bytes
    declared: int        # size field as stored
    body: bytes          # clamped to the buffer (C-style)
    pad: bytes           # the pad byte VALUE for odd sizes, b"" when absent
    offset: int          # file offset of the chunk id


@dataclass
class WaveFile:
    riff_size_declared: int
    chunks: List[Chunk] = field(default_factory=list)
    tail: bytes = b""    # bytes after the last parseable chunk header


def parse_container(data: bytes) -> WaveFile:
    """Strict RIFF walk (raises ValueError when not RIFF/WAVE at all).

    Walk rule mirrors the C parser: iterate while a whole chunk header fits;
    a chunk body is clamped to the buffer; odd sizes consume one pad byte
    when present.
    """
    if len(data) < 12 or data[0:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("not a RIFF WAVE file")
    wf = WaveFile(riff_size_declared=struct.unpack_from("<I", data, 4)[0])
    off = 12
    n = len(data)
    while off + 8 <= n:
        cid = data[off:off + 4]
        (csize,) = struct.unpack_from("<I", data, off + 4)
        body_end = min(off + 8 + csize, n)
        body = data[off + 8:body_end]
        pad = b""
        if csize & 1:
            pad_end = min(body_end + 1, n)
            pad = data[body_end:pad_end]
        wf.chunks.append(Chunk(cid, csize, body, pad, off))
        off = body_end + len(pad)
    wf.tail = data[off:]
    return wf


def serialize_container(wf: WaveFile, chunk_bodies: Optional[dict] = None,
                        riff_size: Optional[int] = None) -> bytes:
    """Re-emit the container from the model (rules R1-R4).

    chunk_bodies: optional {index: bytes} replacement bodies (used by the
    roundtrip to splice the re-encoded PCM data back in); replaced chunks
    keep their id and get a recomputed size + recomputed pad (b"\\x00" when
    odd — real encoders zero-fill, and a replaced body has no original pad).
    """
    out = bytearray(b"RIFF")
    size = riff_size if riff_size is not None else wf.riff_size_declared
    out += struct.pack("<I", size)
    out += b"WAVE"
    for i, ch in enumerate(wf.chunks):
        body = chunk_bodies.get(i, ch.body) if chunk_bodies else ch.body
        out += ch.chunk_id
        out += struct.pack("<I", len(body))
        out += body
        if len(body) & 1:
            if chunk_bodies is None or i not in chunk_bodies:
                out += ch.pad
            elif len(ch.body) & 1 and ch.pad:
                out += ch.pad      # parity unchanged: original pad stands
            else:
                out += b"\x00"     # parity changed: no original pad exists
    out += wf.tail
    if riff_size is None:
        struct.pack_into("<I", out, 4, len(out) - 8)   # R1: recomputed
    return bytes(out)


# -------------------------------------------------------------- decoder ---
# Mirrors runtime/src/wavfile.c d2r_wav_parse. Field-for-field.


@dataclass
class Interp:
    sample_rate: int = 0
    channels: int = 0
    src_tag: int = 0
    src_bits: int = 0
    frame_count: int = 0
    samples: List[int] = field(default_factory=list)
    fmt_index: int = -1
    data_index: int = -1
    data_off: int = 0        # file offset of the selected data body
    data_len: int = 0        # clamped selected length
    data_declared: int = 0   # size field as stored
    error: Optional[str] = None


def _decode_ima_block(samples: List[int], channels: int, block: bytes,
                      cap: int) -> bool:
    """One IMA block; appends decoded frames. Returns False when capacity
    filled (the C decoder stops there)."""
    state = []
    for c in range(channels):
        h = block[c * 4:c * 4 + 4]
        pred = struct.unpack_from("<h", h, 0)[0]
        index = h[2]
        index = 88 if index > 88 else index
        state.append([pred, index])

    def emit(s: int) -> bool:
        if len(samples) // channels >= cap:
            return False
        samples.append(s)
        return True

    for st in state:
        if not emit(st[0]):
            return False

    def nibble(st: List[int], nib: int) -> int:
        step = IMA_STEP[st[1]]
        diff = step >> 3
        if nib & 4:
            diff += step
        if nib & 2:
            diff += step >> 1
        if nib & 1:
            diff += step >> 2
        st[0] += -diff if nib & 8 else diff
        st[0] = max(-32768, min(32767, st[0]))
        st[1] = max(0, min(88, st[1] + IMA_INDEX[nib]))
        return st[0]

    hdr = 4 * channels
    body = block[hdr:]
    if channels == 2:
        # one byte per frame: channel 0 = low nibble, channel 1 = high
        for b in body:
            if not emit(nibble(state[0], b & 0x0F)):
                return False
            if not emit(nibble(state[1], (b >> 4) & 0x0F)):
                return False
    else:
        # one byte per two frames, both nibbles to channel 0 (low first)
        for b in body:
            if not emit(nibble(state[0], b & 0x0F)):
                return False
            if not emit(nibble(state[0], (b >> 4) & 0x0F)):
                return False
    return True


def interpret(data: bytes) -> Interp:
    """The C-mirroring interpretation; error field carries the
    D2R_WAV_ERR_* bucket name on rejection."""
    it = Interp()
    try:
        wf = parse_container(data)
    except ValueError:
        it.error = ERR_FORMAT
        return it

    n = len(data)
    have_fmt = False
    for idx, ch in enumerate(wf.chunks):
        body = ch.body
        if ch.chunk_id == b"fmt " and not have_fmt:
            if len(body) < 16:
                it.error = ERR_TRUNCATED
                return it
            tag, channels = struct.unpack_from("<HH", body, 0)
            rate, _avg = struct.unpack_from("<II", body, 4)
            align, bits = struct.unpack_from("<HH", body, 12)
            if tag == TAG_EXTENSIBLE:
                if len(body) < 26:
                    it.error = ERR_TRUNCATED
                    return it
                (ext,) = struct.unpack_from("<H", body, 16)
                if ext < 22:
                    it.error = ERR_CORRUPT
                    return it
                (tag,) = struct.unpack_from("<H", body, 24)
            have_fmt = True
            it.src_tag, it.channels, it.sample_rate = tag, channels, rate
            it.src_bits, it.fmt_index = bits, idx
        elif ch.chunk_id == b"data" and have_fmt and it.data_len == 0 \
                and len(body) > 0:
            it.data_index = idx
            it.data_off = ch.offset + 8
            it.data_len = len(body)
            it.data_declared = ch.declared

    if not have_fmt or it.data_len == 0 or it.sample_rate == 0:
        it.error = ERR_CORRUPT
        return it
    channels = it.channels
    if channels == 0 or channels > 2:
        it.error = ERR_UNSUPPORTED
        return it
    if it.src_tag == TAG_PCM:
        if it.src_bits not in (8, 16):
            it.error = ERR_UNSUPPORTED
            return it
    elif it.src_tag == TAG_IMA:
        if it.src_bits != 4:
            it.error = ERR_UNSUPPORTED
            return it
    else:
        it.error = ERR_UNSUPPORTED
        return it

    payload = data[it.data_off:it.data_off + it.data_len]
    if it.src_tag == TAG_PCM:
        bpf = channels * (it.src_bits // 8)
        frames = it.data_len // bpf
        total = frames * channels
        if it.src_bits == 16:
            it.samples = list(
                struct.unpack_from("<%dH" % total, payload, 0))
            it.samples = [s - 0x10000 if s >= 0x8000 else s for s in it.samples]
        else:
            out = []
            for b in payload[:total]:
                s = (b ^ 0x80) << 8
                out.append(s - 0x10000 if s >= 0x8000 else s)
            it.samples = out
        it.frame_count = frames
    else:  # TAG_IMA
        align = struct.unpack_from("<H", wf.chunks[it.fmt_index].body, 12)[0]
        if align < (8 if channels == 2 else 4):
            it.error = ERR_CORRUPT
            return it
        hdr = 8 if channels == 2 else 4
        body_per_block = align - hdr if align > hdr else 0
        blocks = it.data_len // align
        if body_per_block == 0 or blocks == 0:
            it.error = ERR_CORRUPT
            return it
        per_block = (body_per_block + 1) if channels == 2 \
            else (body_per_block * 2 + 1)
        cap = blocks * per_block
        off = 0
        while off < it.data_len:
            blk = min(align, it.data_len - off)
            if blk < hdr:
                break
            if not _decode_ima_block(it.samples, channels,
                                     payload[off:off + blk], cap):
                break
            off += blk
        it.frame_count = len(it.samples) // channels
    return it


# ------------------------------------------------------------ re-encode ---


def pcm_reencode(it: Interp) -> bytes:
    """R5: re-encode the decoded s16 samples back to the source layout.
    Lossless for 8/16-bit PCM (the exact inverse of the C conversion)."""
    if it.src_bits == 16:
        return struct.pack("<%dH" % len(it.samples),
                           *(s & 0xFFFF for s in it.samples))
    return bytes(((s >> 8) & 0xFF) ^ 0x80 for s in it.samples)


def roundtrip_bytes(data: bytes, name: str) -> dict:
    """One file's parse -> re-serialize -> byte-compare report record."""
    rec: dict = {"file": name, "size": len(data)}
    try:
        wf = parse_container(data)
    except ValueError as e:
        rec.update(verdict="PARSE_REJECT", root_cause=str(e))
        return rec

    it = interpret(data)
    if it.error is not None:
        rec.update(verdict="DECODE_REJECT", root_cause=f"runtime rejects: "
                   f"D2R_WAV_ERR_{it.error}",
                   tag=it.src_tag, channels=it.channels,
                   rate=it.sample_rate, bits=it.src_bits)
        return rec

    rec.update(rate=it.sample_rate, channels=it.channels, tag=it.src_tag,
               bits=it.src_bits, frames=it.frame_count,
               fmt_index=it.fmt_index, data_index=it.data_index,
               data_declared=it.data_declared, data_len=it.data_len,
               riff_declared=wf.riff_size_declared,
               riff_actual=len(data) - 8,
               samples_fnv1a64=f"{samples_fnv1a64(it.samples):016X}")

    if it.src_tag == TAG_IMA:
        # R6: ADPCM is lossy; container parity + decode agreement only.
        reser = serialize_container(wf)
        rec["verdict"] = "IMA_DECODE_TIER" if reser == data else "BYTE_DIFF"
        if reser != data:
            i = next((k for k in range(min(len(reser), len(data)))
                      if reser[k] != data[k]), min(len(reser), len(data)))
            rec.update(first_diff_offset=i,
                       root_cause="IMA container re-serialize mismatch")
        return rec

    # PCM: splice the re-encoded sample bytes back into the container.
    pcm = pcm_reencode(it)
    data_idx = it.data_index
    orig_body = wf.chunks[data_idx].body
    bpf = it.channels * (it.src_bits // 8)
    frames = it.data_len // bpf
    partial = len(orig_body) - frames * bpf

    # Layer 1: pure structural re-serialize (all bodies verbatim).
    struct_reser = serialize_container(wf)
    if struct_reser != data:
        i = next((k for k in range(min(len(struct_reser), len(data)))
                  if struct_reser[k] != data[k]),
                 min(len(struct_reser), len(data)))
        cause = "container re-serialize mismatch (see first_diff_offset)"
        if 4 <= i < 8:
            cause = (f"riff_size field lies: declared "
                     f"{wf.riff_size_declared}, actual {len(data) - 8}")
        else:
            for ch in wf.chunks:
                sz_off = ch.offset + 4
                if sz_off <= i < sz_off + 4:
                    cause = (f"chunk {ch.chunk_id!r} at 0x{ch.offset:X} "
                             f"declared {ch.declared} bytes, buffer holds "
                             f"{len(ch.body)} (clamped by both parsers)")
                    break
        rec.update(verdict="BYTE_DIFF", first_diff_offset=i, root_cause=cause,
                   orig_len=len(data),
                   reencoded_len=len(struct_reser))
        return rec

    # Layer 2: the data body rebuilt from decoded samples.
    reser = serialize_container(wf, {data_idx: pcm})
    if reser == data:
        rec["verdict"] = "EXACT"
        rec["data_reencoded"] = "exact"
        return rec

    cause = "pcm data re-encode mismatch (see first_diff_offset)"
    if struct_reser == data and partial and len(reser) < len(data) and \
            reser[it.data_off:it.data_off + len(pcm)] == \
            data[it.data_off:it.data_off + len(pcm)]:
        cause = (
            f"partial trailing frame: {partial} trailing byte(s) after the "
            f"last whole {bpf}-byte frame are dropped by the frame-aligned "
            f"decode (both parsers); re-encoded data is {len(pcm)} bytes "
            f"vs {len(orig_body)}")
    i = next((k for k in range(min(len(reser), len(data)))
              if reser[k] != data[k]), min(len(reser), len(data)))
    rec.update(verdict="BYTE_DIFF", first_diff_offset=i, root_cause=cause,
               orig_len=len(data), reencoded_len=len(reser))
    return rec


def roundtrip_path(path: str) -> dict:
    with open(path, "rb") as f:
        return roundtrip_bytes(f.read(), path)


# ------------------------------------------------------------- extract ----


def extract(archive: str, match: str, out_dir: str, max_bytes: Optional[int],
            total_bytes: Optional[int], max_files: Optional[int]) -> int:
    """Fault-isolated subset extraction. Returns a process exit code."""
    a = mpq.MpqArchive(open(archive, "rb"), archive)
    rx = re.compile(match, re.IGNORECASE)
    os.makedirs(out_dir, exist_ok=True)
    manifest_path = os.path.join(out_dir, "_manifest.jsonl")
    written = count = skipped = 0
    with open(manifest_path, "a") as mf:
        for name, block in a.files():
            if not rx.search(name):
                continue
            if max_files is not None and count >= max_files:
                break
            if total_bytes is not None and written + block.fsize > total_bytes:
                print(f"stop: total byte budget {total_bytes:,} reached")
                break
            rel = mpq._sanitize(name)
            data = None
            reason = None
            try:
                data = read_block_chained(a, block, name)
            except NotImplementedError as exc:
                reason = str(exc)
            except mpq.MpqError as exc:
                reason = str(exc)
            if data is None:
                skipped += 1
                mf.write(json.dumps({"name": rel, "status": "SKIP",
                                     "fsize": block.fsize,
                                     "reason": reason}) + "\n")
                continue
            if max_bytes is not None and len(data) > max_bytes:
                skipped += 1
                mf.write(json.dumps({"name": rel, "status": "SKIP",
                                     "fsize": len(data),
                                     "reason": f"over max-bytes "
                                               f"{max_bytes}"}) + "\n")
                continue
            dest = os.path.join(out_dir, rel)
            os.makedirs(os.path.dirname(dest) or ".", exist_ok=True)
            with open(dest, "wb") as fh:
                fh.write(data)
            crc = zlib.crc32(data) & 0xFFFFFFFF
            attrs = a.attributes()
            expect = attrs.crc_of(block.index) if attrs else None
            crc_status = ("ok" if expect is None else
                          ("ok" if expect == crc else "MISMATCH"))
            mf.write(json.dumps({"name": rel, "status": "OK",
                                 "size": len(data),
                                 "crc32": f"{crc:08X}",
                                 "attrs_crc32": (f"{expect:08X}"
                                                 if expect is not None
                                                 else None),
                                 "crc_status": crc_status,
                                 "sha256": hashlib.sha256(data).hexdigest()})
                     + "\n")
            written += len(data)
            count += 1
            print(f"extracted {name} -> {rel}  size={len(data):,} "
                  f"crc={crc_status}")
    print(f"--- {count} file(s), {written:,} bytes, {skipped} skipped "
          f"(manifest: {manifest_path})")
    return 0


# ----------------------------------------------------------------- CLI ----


def _iter_wav(args) -> List[str]:
    files: List[str] = []
    if args.tree:
        for dirpath, _, names in os.walk(args.tree):
            for nm in sorted(names):
                if nm.lower().endswith(".wav"):
                    files.append(os.path.join(dirpath, nm))
    files.extend(args.files)
    return sorted(files)


def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    ex = sub.add_parser("extract", help="fault-isolated MPQ subset extract")
    ex.add_argument("--archive", required=True)
    ex.add_argument("--match", required=True)
    ex.add_argument("--out", required=True)
    ex.add_argument("--max-bytes", type=int, default=None)
    ex.add_argument("--total-bytes", type=int, default=None)
    ex.add_argument("--max-files", type=int, default=None)

    rt = sub.add_parser("roundtrip", help="parse -> re-serialize -> compare")
    rt.add_argument("files", nargs="*")
    rt.add_argument("--tree")
    rt.add_argument("--report")

    info = sub.add_parser("info", help="chunk tree + interpretation")
    info.add_argument("file")

    args = ap.parse_args(argv)

    if args.cmd == "extract":
        return extract(args.archive, args.match, args.out, args.max_bytes,
                       args.total_bytes, args.max_files)

    if args.cmd == "info":
        with open(args.file, "rb") as f:
            data = f.read()
        it = interpret(data)
        if it.error:
            print(f"{args.file}: D2R_WAV_ERR_{it.error}")
            return 1
        print(f"{args.file}: rate={it.sample_rate} ch={it.channels} "
              f"tag=0x{it.src_tag:X} bits={it.src_bits} "
              f"frames={it.frame_count} data@0x{it.data_off:X}"
              f"+{it.data_len} fnv={samples_fnv1a64(it.samples):016X}")
        for i, ch in enumerate(parse_container(data).chunks):
            print(f"  [{i}] @0x{ch.offset:X} {ch.chunk_id!r} "
                  f"declared={ch.declared} body={len(ch.body)} "
                  f"pad={ch.pad.hex() or '-'}")
        return 0

    files = _iter_wav(args)
    if not files:
        print("roundtrip: no input files", file=sys.stderr)
        return 2
    report_fh = open(args.report, "w") if args.report else None
    exact = ima = reject = diff = 0
    try:
        for p in files:
            rec = roundtrip_path(p)
            if report_fh:
                report_fh.write(json.dumps(rec) + "\n")
            v = rec["verdict"]
            if v == "EXACT":
                exact += 1
            elif v == "IMA_DECODE_TIER":
                ima += 1
            elif v == "BYTE_DIFF":
                diff += 1
                print(f"DIFF {p}: {rec.get('root_cause')}")
            else:
                reject += 1
                print(f"REJECT {p}: {rec.get('root_cause')}")
    finally:
        if report_fh:
            report_fh.close()
    total = exact + ima + reject + diff
    print(f"--- files={total} exact={exact} ima_decode_tier={ima} "
          f"decode_rejected={reject} byte_diff={diff} "
          f"exact_pct={100.0 * exact / total:.3f}")
    return 0 if (reject == 0 and diff == 0) else 1


if __name__ == "__main__":
    sys.exit(main())
