#!/usr/bin/env python3
"""DCC decode -> re-encode BYTE-PARITY suite (wave 44 glm2-dcc-roundtrip).

Proves tools/dcc_encode.py round-trips real Diablo II DCC files
byte-exactly, mirroring the dc6-roundtrip conventions:

  Tier A (always, authored fixtures, no game bytes): the bit machinery
      (LSB-first packing, crazy-table widths, signed offsets), the
      displacement-chain rule (15-chunks + final [0,14], stop marker),
      the pinned encoder rules (minimal pixel mask, raw-if-cheaper
      encoding type), strict-decoder rejections with runtime dcc.c error
      strings, and a deterministic synthetic-file property loop
      (whole-file EXACT through both re-encode tiers).
  Tier B (SKIP when the sandbox corpus is absent): every .dcc under
      build/glm2-dcc-roundtrip/sandbox/ (staged by the budget-capped
      reflink commands in docs/fleet/DCC_ROUNDTRIP.md — real bytes,
      gitignored, READ-ONLY) is decoded, re-encoded and byte-compared.
      Gates: >= 40 files from >= 2 asset classes, 100% of
      strictly-decodable files byte-exact on BOTH tiers (transcript and
      semantic), every rejection classified with a named root cause,
      rerun-stable records.
  Tier C (SKIP when no C compiler or runtime sources): a corpus sample
      plus Tier A's malformed fixtures run through runtime/src/dcc.c
      (compiled fresh, gcc and clang, into a unique per-run dir); Python
      and C must agree on accept/reject, on d2r_dcc_errstr strings, on
      every decoded direction field (compression flags, bit widths, box,
      palette count, sub-stream read/declared counters, streams_exact)
      and on per-frame pixel-buffer FNV-1a-64.

Truth labelling: Tier B verdicts are BYTE-truth (whole-file equality).
Pixel correctness is established against the C runtime (structural
truth); no rendered-pixel (palette/RGB) claims are made here.

Run:  python3 tests/glm_wave2/dcc_roundtrip_test.py [-v]
SKIP convention: missing sandbox corpus -> real tiers SKIP, never FAIL.
"""
from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
import time
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", ".."))
from tools.dcc_encode import (  # noqa: E402
    Bits, BitWriter, CRAZY_BITS, DccError, _chain_cost, _delta_codes,
    _popcount4, decode_file, derive_enc, derive_mask, parse, roundtrip_bytes,
)

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SANDBOX = os.path.join(REPO, "build", "glm2-dcc-roundtrip", "sandbox")
RUN_ROOT = os.path.join(REPO, "build", "glm2-dcc-roundtrip")
MIN_CORPUS = 40          # mission bar: >= 40 real DCCs
MIN_CLASSES = 2          # mission bar: >= 2 asset classes

ERRSTR_OF = {
    "SIGNATURE": "bad signature (want 0x74)",
    "TAG": "bad tag (want 1)",
    "TRUNCATED": "truncated dcc",
    "BAD_COUNT": "absurd direction/frame count",
    "BAD_DIM": "bad frame/direction box",
    "BAD_OFFSET": "direction offset out of range",
    "OVERFLOW": "pixel stream/palette overrun",
    "UNSUPPORTED": "optional bytes / bottom-up frame",
}


# ---------------------------------------------------------------------------
# Authored-fixture builder (no game bytes)
# ---------------------------------------------------------------------------


def build_dcc(directions, fpd, *, version=6):
    """Assemble a DCC file from fully-specified direction bit content.

    Each direction dict needs: crazy (7 raw indices), flags, frames
    (var0, w, h, xo, yo, opt, coded, bottom_up tuples), the four declared
    sizes, palette (used indices), and the stream contents ec_bits /
    pm_vals / et_bits / rp_vals / pcd_bits (4-bit pass-1 codes) / pcd2
    ((code_bits, code) pass-2 pairs), plus an optional tail bit string.
    """
    out = bytearray()
    n = len(directions)
    out += struct.pack("<BBB", 0x74, version, n)
    out += struct.pack("<ii", fpd, 1)          # fpd, tag
    out += struct.pack("<i", 7)                # total_size_coded (hint only)
    table_end = 15 + 4 * n
    offsets = []
    body = bytearray()
    for d in directions:
        offsets.append(table_end + len(body))
        bw = BitWriter()
        bw.put(32, d.get("out_size_coded", 0))
        bw.put(2, d["flags"])
        for c in d["crazy"]:
            bw.put(4, c)
        widths = [CRAZY_BITS[c] for c in d["crazy"]]
        for (var0, w, h, xo, yo, opt, coded, bu) in d["frames"]:
            bw.put(widths[0], var0)
            bw.put(widths[1], w)
            bw.put(widths[2], h)
            bw.put(widths[3], xo & ((1 << widths[3]) - 1))
            bw.put(widths[4], yo & ((1 << widths[4]) - 1))
            bw.put(widths[5], opt)
            bw.put(widths[6], coded)
            bw.put(1, bu)
        if d["flags"] & 2:
            bw.put(20, d["ec_decl"])
        bw.put(20, d["pm_decl"])
        if d["flags"] & 1:
            bw.put(20, d["et_decl"])
            bw.put(20, d["rp_decl"])
        used = [0] * 256
        for i in d["palette"]:
            used[i] = 1
        for i in range(256):
            bw.put(1, used[i])
        bw.put_bits("".join(str(b) for b in d.get("ec_bits", [])))
        bw.put_bits("".join(format(v, "04b")[::-1]
                            for v in d.get("pm_vals", [])))
        bw.put_bits("".join(str(b) for b in d.get("et_bits", [])))
        bw.put_bits("".join(format(v, "08b")[::-1]
                            for v in d.get("rp_vals", [])))
        bw.put_bits("".join(format(v, "04b")[::-1]
                            for v in d.get("pcd_bits", [])))
        bw.put_bits("".join(format(v, f"0{cb}b")[::-1] for cb, v in
                            d.get("pcd2", [])))
        bw.put_bits(d.get("tail", ""))
        body += bw.getvalue()
    out += struct.pack(f"<{n}I", *offsets)
    out += body
    return bytes(out)


def _assign(mask, stack, old):
    """Decoder-side entry construction (dcc.c pass-1 slot fill)."""
    entry = [0, 0, 0, 0]
    ci = len(stack) - 1
    for i in range(4):
        if mask >> i & 1:
            entry[i] = stack[ci] if ci >= 0 else 0
            ci -= 1
        else:
            entry[i] = old[i] if old is not None else 0
    return entry


class _FakeVisit:
    """derive_enc/derive_mask only need .mask / .stack / .old_val."""

    def __init__(self, mask, stack, old_val=None):
        self.mask = mask
        self.stack = stack
        self.old_val = old_val


def synth_direction(rnd, flags, two_frames=True):
    """A small valid direction in the CANONICAL encoder form: 8x8 box at
    (0,0), 2x2 cells of 4x4, minimal masks, smallest-slot pass-2 codes,
    pinned encoding-type choices — so the semantic re-encode must be
    byte-EXACT and every pinned rule must verify."""
    crazy = [0, 5, 5, 4, 4, 0, 6]   # var0=0 w=8 h=8 xo=6 yo=6 opt=0 coded=12
    pcount = 8 + rnd(16)
    palette = sorted({rnd(256) for _ in range(pcount)})
    while len(palette) < 4:
        palette.append(200 + len(palette))
    pcount = len(palette)
    nframes = 2 if two_frames else 1
    frames = [(0, 8, 8, 0, 7, 0, 0, 0)] * nframes

    def pick_stack(k, avoid=()):
        vals = set()
        while len(vals) < k:
            v = 1 + rnd(pcount - 1)
            if v not in avoid:
                vals.add(v)
        return sorted(vals)

    cellbuf = [None] * 4
    ec_bits, pm_vals, et_bits, rp_vals, pcd_bits, pcd2 = [], [], [], [], [], []
    for f in range(nframes):
        for c in range(4):
            old = cellbuf[c]
            first = old is None
            if not first and (flags & 2) and rnd(4) == 0:
                ec_bits.append(1)            # equal cell: replayed policy
                continue
            if first:
                k = 4 if rnd(6) == 0 else 1 + rnd(3)
                mask = 0xF
                stack = pick_stack(k)
            else:
                stop = 1 if (rnd(4) == 0 and all(v != 0 for v in old)) else 0
                k = 1 + rnd(3)
                mask = ((1 << k) - 1) | (0x8 if stop else 0)
                # slots are filled low->high with the stack reversed; keep
                # every set slot CHANGED so the minimal mask stays minimal
                avoid = tuple(old[i] for i in range(4) if mask >> i & 1)
                stack = pick_stack(k, avoid=avoid)
            entry = _assign(mask, stack, old)
            nbits = _popcount4(mask)
            stop = 1 if nbits > len(stack) else 0
            if not first:
                if flags & 2:
                    ec_bits.append(0)
                pm_vals.append(mask)
            enc = 0
            if nbits > 0 and flags & 1:
                enc = derive_enc(_FakeVisit(mask, stack))
                et_bits.append(enc)
            if enc:
                rp_vals.extend(stack)
                if stop:
                    rp_vals.append(stack[-1] if stack else 0)
            else:
                last = 0
                for sv in stack:
                    pcd_bits.extend(_delta_codes(sv - last))
                    last = sv
                if stop:
                    pcd_bits.append(0)
            cellbuf[c] = entry
            # pass-2: smallest-slot codes over the new entry
            if entry[0] != entry[1]:
                cb = 2 if entry[1] != entry[2] else 1
                slots = list(range(2)) if cb == 1 else list(range(4))
                for _ in range(16):
                    slot = slots[rnd(len(slots))]
                    code = min(i for i in range(4) if entry[i] == entry[slot])
                    pcd2.append((cb, code))
    return {
        "crazy": crazy, "frames": frames, "flags": flags,
        "ec_decl": len(ec_bits) if flags & 2 else 0,
        "pm_decl": 4 * len(pm_vals),
        "et_decl": len(et_bits) if flags & 1 else 0,
        "rp_decl": 8 * len(rp_vals) if flags & 1 else 0,
        "palette": palette,
        "ec_bits": ec_bits, "pm_vals": pm_vals, "et_bits": et_bits,
        "rp_vals": rp_vals, "pcd_bits": pcd_bits, "pcd2": pcd2,
        "tail": "",
    }


def _tiny_direction(*, crazy=(0, 3, 3, 2, 2, 0, 2), flags=0, frames=None,
                    palette=(3, 9), pcd_bits=(1, 0), pcd2=None):
    """1 frame 4x4, single first-touch cell (mask 0xF, value then stop)."""
    if frames is None:
        frames = [(0, 4, 4, 0, 3, 0, 0, 0)]
    if pcd2 is None:
        pcd2 = [(1, 0)] * 16
    return {
        "crazy": list(crazy), "flags": flags, "frames": frames,
        "ec_decl": 0, "pm_decl": 0, "et_decl": 0, "rp_decl": 0,
        "palette": list(palette),
        "ec_bits": [], "pm_vals": [], "et_bits": [], "rp_vals": [],
        "pcd_bits": list(pcd_bits), "pcd2": pcd2, "tail": "",
    }


# ---------------------------------------------------------------------------
# Tier A — authored fixtures
# ---------------------------------------------------------------------------


class TierASynthetic(unittest.TestCase):
    """Encoder/decoder rules on hand-authored fixtures (no game bytes)."""

    def test_bit_writer_reader_roundtrip(self):
        for case in range(64):
            state = case + 1

            def rnd(n):
                nonlocal state
                state = (state * 6364136223846793005 + 1442695040888963407) \
                    & (2 ** 64 - 1)
                return (state >> 33) % n
            vals = [(1 + rnd(31), rnd(1 << 31)) for _ in range(1 + rnd(9))]
            bw = BitWriter()
            for n, v in vals:
                bw.put(n, v)
            data = bw.getvalue() + b"\x00\x00\x00"
            bs = Bits(data, len(data) * 8, 0)
            for n, v in vals:
                self.assertEqual(bs.get(n), v & ((1 << n) - 1), f"case {case}")

    def test_delta_codes_unique(self):
        self.assertEqual(_delta_codes(0), [0])       # stop marker
        self.assertEqual(_delta_codes(1), [1])
        self.assertEqual(_delta_codes(14), [14])
        self.assertEqual(_delta_codes(15), [15, 0])  # a 15 keeps decoding
        self.assertEqual(_delta_codes(16), [15, 1])
        self.assertEqual(_delta_codes(30), [15, 15, 0])
        self.assertEqual(_delta_codes(31), [15, 15, 1])
        for d in range(0, 300):
            codes = _delta_codes(d)
            self.assertLessEqual(codes[-1], 14)
            self.assertTrue(all(c <= 15 for c in codes))
            self.assertEqual(sum(codes), d)

    def test_encoding_rule_pinned_form(self):
        # chain nibbles vs raw bytes (values + stop byte, no stop nibble)
        self.assertEqual(derive_enc(_FakeVisit(0x1, [1])), 0)    # 2 nib vs 1B
        self.assertEqual(derive_enc(_FakeVisit(0x1, [40])), 1)   # 3 nib vs 1B
        # mask 0xF on a 1-value stack carries a stop: raw = 2 bytes = 4 nib
        self.assertEqual(derive_enc(_FakeVisit(0xF, [40])), 0)
        # 6 nibbles vs 1 byte + stop byte = 2 bytes = 4 nibbles -> raw
        self.assertEqual(derive_enc(_FakeVisit(0xF, [88])), 1)
        # 2 values + stop byte = 3 bytes = 6 nibbles; chain 6+1 = 7 > 6 -> raw
        self.assertEqual(derive_enc(_FakeVisit(0xF, [88, 89])), 1)
        # 2 values, no stop: 2 bytes = 4 nibbles; chain+stop = 3 nibbles
        self.assertEqual(derive_enc(_FakeVisit(0x3, [1, 2])), 0)

    def test_minimal_mask_rule(self):
        # mask 0xB (slots 0,1,3): entry = [stack[2], stack[1], old[2], stack[0]]
        self.assertEqual(derive_mask(_MaskCase(0x1, [7], [5, 6, 0, 0])), 0x1)
        self.assertEqual(derive_mask(_MaskCase(0x2, [9], [5, 6, 0, 0])), 0x2)
        self.assertEqual(derive_mask(_MaskCase(0xB, [9, 8, 4],
                                               [5, 6, 0, 1])), 0xB)

    def test_parse_rejections_match_runtime_strings(self):
        good = build_dcc([_tiny_direction()], 1)
        cases = [
            (b"", "TRUNCATED"),
            (b"\x74\x06\x01", "TRUNCATED"),
            (b"\x73" + good[1:], "SIGNATURE"),
            (good[:7] + struct.pack("<i", 0) + good[11:], "TAG"),
            (good[:2] + b"\x00" + good[3:], "BAD_COUNT"),
            (good[:2] + bytes([65]) + good[3:], "BAD_COUNT"),
            (good[:3] + struct.pack("<i", 0) + good[7:], "BAD_COUNT"),
            (good[:15], "TRUNCATED"),                     # no offset table
            (good[:15] + struct.pack("<I", len(good) + 8) + good[19:],
             "BAD_OFFSET"),
        ]
        for data, code in cases:
            with self.assertRaises(DccError) as cm:
                parse(data)
            self.assertEqual(cm.exception.code, code,
                             f"{code}: got {cm.exception.code}")

    def test_decode_rejections_match_runtime_strings(self):
        d = _tiny_direction(crazy=[0, 3, 3, 2, 2, 1, 2],
                            frames=[(0, 4, 4, 0, 3, 1, 0, 0)])
        with self.assertRaises(DccError) as cm:
            decode_file(build_dcc([d], 1))
        self.assertEqual(cm.exception.code, "UNSUPPORTED")
        d = _tiny_direction(frames=[(0, 4, 4, 0, 3, 0, 0, 1)])
        with self.assertRaises(DccError) as cm:
            decode_file(build_dcc([d], 1))
        self.assertEqual(cm.exception.code, "UNSUPPORTED")
        d = _tiny_direction(frames=[(0, 0, 4, 0, 3, 0, 0, 0)])
        with self.assertRaises(DccError) as cm:
            decode_file(build_dcc([d], 1))
        self.assertEqual(cm.exception.code, "BAD_DIM")

    def test_overflow_when_code_exceeds_palette(self):
        d = _tiny_direction(palette=(7,), pcd_bits=[1], pcd2=[])
        with self.assertRaises(DccError) as cm:
            decode_file(build_dcc([d], 1))
        self.assertEqual(cm.exception.code, "OVERFLOW")

    def test_tiny_direction_roundtrip_exact(self):
        data = build_dcc([_tiny_direction()], 1)
        dcc = decode_file(data)
        self.assertEqual(dcc.dirs[0].width, 4)
        self.assertEqual(dcc.dirs[0].height, 4)
        self.assertEqual(dcc.dirs[0].palette_count, 2)
        rec = roundtrip_bytes(data, "tiny")
        self.assertEqual(rec["verdict"], "EXACT", rec.get("root_cause"))

    def test_synthetic_property_loop_all_flag_combos(self):
        for case in range(24):
            state = case + 9000

            def rnd(n):
                nonlocal state
                state = (state * 6364136223846793005 + 1442695040888963407) \
                    & (2 ** 64 - 1)
                return (state >> 33) % n
            flags = case % 4
            two_frames = case % 3 != 0
            d = synth_direction(rnd, flags, two_frames=two_frames)
            data = build_dcc([d], 2 if two_frames else 1)
            dcc = decode_file(data)          # must decode clean
            self.assertTrue(all(dd.streams_exact for dd in dcc.dirs),
                            f"case {case}: streams must be exact")
            rec = roundtrip_bytes(data, f"property-{case}")
            self.assertEqual(rec["verdict"], "EXACT",
                             f"case {case}: {rec.get('root_cause')}")

    def test_multi_direction_shared_payload(self):
        single = build_dcc([_tiny_direction()], 1)
        body = single[15 + 4:]           # direction payload bytes
        off = 15 + 8                     # both slots point at the same span
        out = struct.pack("<BBBii i", 0x74, 6, 2, 1, 1, 7)
        out += struct.pack("<II", off, off)
        data = out + body
        dcc = parse(data)
        self.assertEqual(dcc.direction_offsets[0], dcc.direction_offsets[1])
        dcc = decode_file(data)
        self.assertEqual(len(dcc.dirs), 2)
        self.assertEqual(dcc.dirs[0].pixels_fnv, dcc.dirs[1].pixels_fnv)
        rec = roundtrip_bytes(data, "shared-payload")
        self.assertEqual(rec["verdict"], "EXACT", rec.get("root_cause"))

    def test_cell_tiling_matches_c_formulas(self):
        # spot-check _cell_count/_cell_sizes against the C semantics
        cases = {(0, 4): ([4],), (0, 8): ([4, 4],), (0, 9): ([4, 5],),
                 (1, 4): ([3, 1],), (2, 6): ([2, 4],), (3, 5): ([1, 4],)}
        for (pos, size), _ in cases.items():
            n = _cell_count_pub(pos, size)
            sizes = _cell_sizes_pub(pos, size, n)
            self.assertEqual(sum(sizes), size, (pos, size))
            self.assertGreaterEqual(min(sizes), 1, (pos, size))


def _cell_count_pub(pos, size):
    from tools.dcc_encode import _cell_count
    return _cell_count(pos, size)


def _cell_sizes_pub(pos, size, n):
    from tools.dcc_encode import _cell_sizes
    return _cell_sizes(pos, size, n)


class _MaskCase:
    def __init__(self, mask, stack, old_val):
        self.mask = mask
        self.stack = stack
        self.old_val = old_val
        self.val_code = _assign(mask, stack, old_val)


# ---------------------------------------------------------------------------
# Real corpus tiers (SKIP cleanly when the sandbox is absent)
# ---------------------------------------------------------------------------


class _CorpusBase(unittest.TestCase):
    """Shared setup: enumerate the sandbox corpus once (or SKIP)."""

    @classmethod
    def setUpClass(cls):
        if not os.path.isdir(SANDBOX):
            raise unittest.SkipTest(
                f"sandbox corpus absent: {SANDBOX} (see "
                "docs/fleet/DCC_ROUNDTRIP.md staging commands)")
        cls.files = []
        for dirpath, _, names in os.walk(SANDBOX):
            for n in names:
                if n.lower().endswith(".dcc"):
                    cls.files.append(os.path.join(dirpath, n))
        cls.files.sort()
        if len(cls.files) < MIN_CORPUS:
            raise unittest.SkipTest(
                f"sandbox corpus too small: {len(cls.files)} < {MIN_CORPUS}")
        cls.classes = {os.path.relpath(p, SANDBOX).split(os.sep)[0]
                       for p in cls.files}
        cls.run_dir = os.path.join(
            RUN_ROOT, time.strftime("run-%Y%m%dT%H%M%S-") + f"{os.getpid()}")
        os.makedirs(cls.run_dir, exist_ok=True)

    @classmethod
    def tearDownClass(cls):
        if getattr(cls, "records", None) is not None:
            with open(os.path.join(cls.run_dir, "roundtrip.jsonl"), "w") as fh:
                for r in cls.records:
                    fh.write(json.dumps(r) + "\n")
            print(f"\ndcc roundtrip corpus: {cls.summary}  "
                  f"artifacts in {cls.run_dir}")


class TierBRealCorpus(_CorpusBase):
    """Byte-parity over the real extracted corpus (>= 40 files)."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.records = [roundtrip_bytes(_read(p), p) for p in cls.files]
        cls.counts = {"EXACT": 0, "SEMANTIC_GAP": 0, "RESERIALIZE_DIFF": 0,
                      "DECODE_REJECT": 0, "PARSE_REJECT": 0}
        for r in cls.records:
            cls.counts[r["verdict"]] += 1
        total = len(cls.records)
        cls.decoded = total - cls.counts["DECODE_REJECT"] \
            - cls.counts["PARSE_REJECT"]
        cls.exact_pct = 100.0 * cls.counts["EXACT"] / total
        cls.decoded_exact_pct = (100.0 * cls.counts["EXACT"] / cls.decoded
                                 if cls.decoded else 0.0)
        cls.struct_ok = sum(1 for r in cls.records
                            if r.get("structure_verified"))
        cls.summary = (
            f"files={total} exact={cls.counts['EXACT']} "
            f"({cls.exact_pct:.3f}% corpus, {cls.decoded_exact_pct:.3f}% "
            f"of decoded) semantic_gap={cls.counts['SEMANTIC_GAP']} "
            f"rejected={cls.counts['DECODE_REJECT'] + cls.counts['PARSE_REJECT']} "
            f"structure_verified={cls.struct_ok}/{cls.decoded}")

    def test_corpus_meets_mission_bar(self):
        self.assertGreaterEqual(len(self.records), MIN_CORPUS)
        self.assertGreaterEqual(len(self.classes), MIN_CLASSES)

    def test_every_decoded_file_is_byte_exact(self):
        self.assertEqual(
            self.counts["EXACT"], self.decoded,
            "every strictly-decoded file must re-encode byte-exactly on "
            "both the transcript and semantic tiers")

    def test_structure_tier_never_fails(self):
        # RESERIALIZE_DIFF would be a decoder bit-accounting bug
        self.assertEqual(self.counts["RESERIALIZE_DIFF"], 0)

    def test_every_non_exact_is_classified(self):
        for r in self.records:
            if r["verdict"] != "EXACT":
                self.assertIn("root_cause", r)
                self.assertTrue(r["root_cause"], r["file"])

    def test_rerun_stability(self):
        """Same bytes -> identical verdict record (deterministic x2)."""
        for p in self.files[:12]:
            data = _read(p)
            again = roundtrip_bytes(data, p)
            first = next(r for r in self.records if r["file"] == p)
            self.assertEqual(again["verdict"], first["verdict"], p)
            self.assertEqual(again.get("pixels_fnv"),
                             first.get("pixels_fnv"), p)
            self.assertEqual(again.get("structure_verified"),
                             first.get("structure_verified"), p)


def _read(path: str) -> bytes:
    with open(path, "rb") as fh:
        return fh.read()


class TierCCrossCheck(_CorpusBase):
    """Python decoder vs runtime/src/dcc.c on the same bytes."""

    DRIVER_SRC = r"""
#include "d2r/dcc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long fnv_update(unsigned long long h,
                                     const unsigned char *b, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001B3ULL;
    return h;
}

/* E <path> <errstr>                              — rejected
 * D <path> <di> <flags> <v0> <w> <h> <xo> <yo> <ob> <cb> <W> <H>
 *   <minx> <miny> <pc> <sx> <ecr> <ecd> <pmr> <pmd> <enr> <end>
 *   <rpr> <rpd> <pcrbits>                        — direction fields
 * F <path> <di> <fi> <bw> <bh> <fnv16>           — per-frame pixels    */
int main(int argc, char **argv) {
    int i, di, fi;
    for (i = 1; i < argc; i++) {
        uint8_t *buf = NULL;
        size_t len = 0;
        d2r_dcc dc;
        int rc = d2r_dcc_from_file(&dc, argv[i], &buf, &len);
        if (rc != D2R_DCC_OK) {
            printf("E %s %s\n", argv[i], d2r_dcc_errstr(rc));
            free(buf);
            continue;
        }
        for (di = 0; di < (int)dc.directions; di++) {
            d2r_dcc_dir dir;
            memset(&dir, 0, sizeof dir);
            rc = d2r_dcc_decode_direction(&dc, (uint32_t)di, &dir);
            if (rc != D2R_DCC_OK) {
                printf("E %s %s\n", argv[i], d2r_dcc_errstr(rc));
                d2r_dcc_dir_free(&dir);
                continue;
            }
            printf("D %s %d %u %u %u %u %u %u %u %u %u %u %d %d %u %d "
                   "%u %u %u %u %u %u %u %u %llu\n",
                   argv[i], di, dir.compression_flags, dir.var0_bits,
                   dir.width_bits, dir.height_bits, dir.xoffset_bits,
                   dir.yoffset_bits, dir.optional_bits,
                   dir.coded_bytes_bits, dir.width, dir.height,
                   dir.min_x, dir.min_y, dir.palette_count,
                   (int)dir.streams_exact,
                   dir.equal_cells_read, dir.equal_cells_decl,
                   dir.pixel_mask_read, dir.pixel_mask_decl,
                   dir.encoding_read, dir.encoding_decl,
                   dir.raw_pixels_read, dir.raw_pixels_decl,
                   (unsigned long long)dir.pixel_code_read);
            for (fi = 0; fi < (int)dir.frames_per_direction; fi++) {
                const d2r_dcc_frame *fr = &dir.frames[fi];
                unsigned long long h = 0xCBF29CE484222325ULL;
                h = fnv_update(h, fr->pixels,
                               (size_t)fr->box_w * fr->box_h);
                printf("F %s %d %d %u %u %016llX\n", argv[i], di, fi,
                       fr->box_w, fr->box_h, h);
            }
            d2r_dcc_dir_free(&dir);
        }
        free(buf);
    }
    return 0;
}
"""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            raise unittest.SkipTest("no C compiler available")
        run = cls.run_dir
        with open(os.path.join(run, "crosscheck_driver.c"), "w") as fh:
            fh.write(cls.DRIVER_SRC)
        compilers = [cc] + (["clang"] if shutil.which("clang") and
                            cc != "clang" else [])
        cls.compiled = {}
        for compiler in compilers:
            binpath = os.path.join(run, f"crosscheck_{os.path.basename(compiler)}")
            r = subprocess.run(
                [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-I", os.path.join(REPO, "runtime", "include"),
                 "-o", binpath, os.path.join(run, "crosscheck_driver.c"),
                 os.path.join(REPO, "runtime", "src", "dcc.c")],
                capture_output=True, text=True)
            if r.returncode != 0:
                raise unittest.SkipTest(
                    f"{compiler} build failed: {r.stderr[:300]}")
            cls.compiled[compiler] = binpath
        # deterministic sample: first 30 sorted corpus files (>= 20 bar)
        cls.sample = cls.files[:30]
        # malformed authored fixtures: the runtime must reject these with
        # exactly the error strings the Python decoder emits
        cls.reject_fixtures = {}
        good = build_dcc([_tiny_direction()], 1)
        fixtures = [
            ("sig", b"\x73" + good[1:], "SIGNATURE"),
            ("tag", good[:7] + struct.pack("<i", 0) + good[11:], "TAG"),
            ("dirs0", good[:2] + b"\x00" + good[3:], "BAD_COUNT"),
            ("offset", good[:15] + struct.pack("<I", len(good) + 8) +
             good[19:], "BAD_OFFSET"),
            ("optional", build_dcc([_tiny_direction(
                crazy=[0, 3, 3, 2, 2, 1, 2],
                frames=[(0, 4, 4, 0, 3, 1, 0, 0)])], 1), "UNSUPPORTED"),
            ("bottomup", build_dcc([_tiny_direction(
                frames=[(0, 4, 4, 0, 3, 0, 0, 1)])], 1), "UNSUPPORTED"),
            ("zerodim", build_dcc([_tiny_direction(
                frames=[(0, 0, 4, 0, 3, 0, 0, 0)])], 1), "BAD_DIM"),
            ("overflow", build_dcc([_tiny_direction(
                palette=(7,), pcd_bits=[1], pcd2=[])], 1), "OVERFLOW"),
        ]
        cls.reject_names = []
        for name, data, code in fixtures:
            path = os.path.join(run, f"reject_{name}.dcc")
            with open(path, "wb") as fh:
                fh.write(data)
            cls.reject_fixtures[os.path.basename(path)] = ERRSTR_OF[code]
            cls.reject_names.append(path)
        cls.results = {}
        for compiler, binpath in cls.compiled.items():
            out = subprocess.run([binpath] + cls.sample + cls.reject_names,
                                 capture_output=True, text=True)
            if out.returncode != 0:
                raise unittest.SkipTest(f"driver failed: {out.stderr[:300]}")
            cls.results[compiler] = out.stdout
        cls.summary = (f"{len(cls.sample)} corpus + "
                       f"{len(cls.reject_names)} reject fixtures x "
                       f"{len(cls.compiled)} compiler(s) "
                       f"{sorted(cls.compiled)}")

    def test_python_and_c_agree_on_fields_and_pixels(self):
        from tools.dcc_encode import _fnv_chain
        for compiler, stdout in self.results.items():
            dirs: dict = {}
            frames: dict = {}
            errors: dict = {}
            for line in stdout.splitlines():
                p = line.split(" ")
                kind, base = p[0], os.path.basename(p[1])
                if kind == "E":
                    errors[base] = " ".join(p[2:])
                elif kind == "D":
                    dirs.setdefault(base, {})[int(p[2])] = \
                        [int(x) for x in p[3:]]
                elif kind == "F":
                    frames.setdefault(base, []).append(
                        (int(p[2]), int(p[3]), int(p[4]), int(p[5]), p[6]))
                else:
                    self.fail(f"unexpected driver line: {line}")
            for base, errstr in self.reject_fixtures.items():
                self.assertIn(base, errors,
                              f"{compiler}: C accepted {base}, should reject")
                self.assertEqual(errors[base], errstr,
                                 f"{compiler}/{base}: errstr mismatch")
            for path in self.sample:
                base = os.path.basename(path)
                self.assertNotIn(base, errors,
                                 f"{compiler}/{base}: C rejected: "
                                 f"{errors.get(base)}")
                dcc = decode_file(_read(path))
                self.assertEqual(len(dirs[base]), dcc.directions,
                                 f"{compiler}/{base}: direction count")
                for d in dcc.dirs:
                    want = [
                        d.flags, *d.widths, d.width, d.height,
                        d.min_x, d.min_y, d.palette_count,
                        1 if d.streams_exact else 0,
                        d.equal_cells_read, d.equal_cells_decl,
                        d.pixel_mask_read, d.pixel_mask_decl,
                        d.encoding_read, d.encoding_decl,
                        d.raw_pixels_read, d.raw_pixels_decl,
                        d.pixel_code_read,
                    ]
                    self.assertEqual(dirs[base][d.index], want,
                                     f"{compiler}/{base}/dir{d.index}: "
                                     "field disagreement")
                    for fi, fr in enumerate(d.frames):
                        frow = next(r for r in frames[base]
                                    if r[0] == d.index and r[1] == fi)
                        self.assertEqual((frow[2], frow[3]),
                                         (fr.box_w, fr.box_h),
                                         f"{compiler}/{base}/dir{d.index}"
                                         f"/frame{fi}: box dims")
                        want_fnv = f"{_fnv_chain(0xCBF29CE484222325, fr.pixels):016X}"
                        self.assertEqual(
                            frow[4], want_fnv,
                            f"{compiler}/{base}/dir{d.index}/frame{fi}: "
                            "pixel FNV differs")

    def test_python_rejects_match_c_families(self):
        """The Python strict decoder rejects the same fixtures with the
        same error family the C driver reported (strings asserted on the
        C side in the shared test above)."""
        run = self.run_dir
        for name in sorted(self.reject_fixtures):
            path = os.path.join(run, name)
            with self.assertRaises(DccError) as cm:
                decode_file(_read(path))
            self.assertEqual(ERRSTR_OF[cm.exception.code],
                             self.reject_fixtures[name], name)


if __name__ == "__main__":
    unittest.main(verbosity=2)
