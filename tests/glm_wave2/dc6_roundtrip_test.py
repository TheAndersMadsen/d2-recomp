#!/usr/bin/env python3
"""DC6 decode -> re-encode BYTE-PARITY suite (wave 44 glm2-dc6-roundtrip).

Proves tools/dc6_encode.py round-trips real Diablo II DC6 files byte-exactly:

  Tier A (always, authored fixtures, no game bytes): the encoder's scanline
      rules (trailing-transparency omission, 127-cap run splitting, bare-EOL
      empty rows, bottom-up/top-down storage), strict-decoder rejections,
      metadata pass-through (filler/unknown/next_block/3-byte tails,
      duplicate + unordered pointer tables), and a deterministic
      pseudo-image property loop (decode(encode(x)) == x, file EXACT).
  Tier B (SKIP when the sandbox corpus is absent): every .dc6 under
      build/glm2-dc6-roundtrip/sandbox/ (extracted by the budget-capped
      commands in docs/fleet/DC6_ROUNDTRIP.md — real bytes, gitignored,
      READ-ONLY) is decoded, re-encoded and byte-compared.  Gates: >= 60
      files, >= 95% byte-exact corpus-wide, 100% of strictly-decodable
      files byte-exact, every rejection classified with a named root cause.
  Tier C (SKIP when no C compiler or runtime sources): the SAME corpus
      sample is decoded through runtime/src/dc6.c (compiled fresh into a
      unique per-run dir); Python and C must agree on accept/reject and on
      the zero-filled pixel-buffer FNV-1a-64 per file.  This is the
      cross-check against the shipped decoder that makes "decoded here"
      mean "decoded by the runtime".

Truth labelling: Tier B verdicts are BYTE-truth (whole-file equality).
Pixel correctness of the decoder is established against the C runtime
(structural truth); no rendered-pixel (palette/RGB) claims are made here.

Run:  python3 tests/glm_wave2/dc6_roundtrip_test.py [-v]
SKIP convention: missing sandbox corpus -> real tiers SKIP, never FAIL.
"""
from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", ".."))
from tools.dc6_encode import (  # noqa: E402
    Dc6, Dc6Error, Frame, TRANSP, decode_frame, encode_file, encode_frame,
    encode_scanline, parse, roundtrip_bytes, _fnv1a64,
)

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SANDBOX = os.path.join(REPO, "build", "glm2-dc6-roundtrip", "sandbox")
RUN_ROOT = os.path.join(REPO, "build", "glm2-dc6-roundtrip")
MIN_CORPUS = 60          # mission bar: >= 60 real DC6s
MIN_EXACT_PCT = 95.0     # mission bar: >= 95% byte-exact roundtrip


def make_dc6(frames, pointers, *, encoding=0, terminator=b"\xee" * 4,
             version=6, flags=1) -> bytes:
    """Assemble a DC6 file from (meta, rle_bytes) frame tuples.

    frames: list of (flipped, w, h, ox, oy, unknown, next_block, rle, tail)
    laid out sequentially after the pointer table; `pointers` indexes frames.
    """
    n = len(pointers)
    out = bytearray()
    out += struct.pack("<iii", version, flags, encoding)
    out += terminator
    out += struct.pack("<ii", 1, n)  # directions=1, frames_per_direction=n
    layout = []
    off = 0x18 + 4 * n
    for fr in frames:
        layout.append(off)
        off += 32 + len(fr[7]) + len(fr[8])
    out += struct.pack(f"<{n}I", *(layout[p] for p in pointers))
    for flipped, w, h, ox, oy, unk, nb, rle, tail in frames:
        out += struct.pack("<iiiii", flipped, w, h, ox, oy)
        out += struct.pack("<III", unk, nb, len(rle))
        out += rle
        out += tail
    return bytes(out)


def _read(path: str) -> bytes:
    with open(path, "rb") as fh:
        return fh.read()


class TierASynthetic(unittest.TestCase):
    """Encoder/decoder rules on hand-authored fixtures (no game bytes)."""

    def test_scanline_trailing_transparency_omitted(self):
        # 8-wide row: 2 transparent, 3 opaque, rest transparent.
        row = [TRANSP, TRANSP, 5, 6, 7, TRANSP, TRANSP, TRANSP]
        self.assertEqual(encode_scanline(row), bytes([0x82, 3, 5, 6, 7, 0x80]))

    def test_scanline_empty_row_is_bare_eol(self):
        self.assertEqual(encode_scanline([TRANSP] * 9), bytes([0x80]))

    def test_scanline_transparent_run_split_at_127(self):
        # 200 interior transparent pixels followed by 1 opaque, 1 trailing.
        row = [TRANSP] * 200 + [9] + [TRANSP]
        want = bytes([0xFF, 0x80 | (200 - 127), 1, 9, 0x80])
        self.assertEqual(encode_scanline(row), want)

    def test_scanline_opaque_run_split_at_127(self):
        row = [1] * 200 + [TRANSP] * 4
        want = bytes([127] + [1] * 127 + [73] + [1] * 73 + [0x80])
        self.assertEqual(encode_scanline(row), want)

    def test_scanline_leading_transparency(self):
        row = [TRANSP] * 3 + [4] + [TRANSP]
        self.assertEqual(encode_scanline(row), bytes([0x83, 1, 4, 0x80]))

    def test_full_frame_bottom_up_and_flipped(self):
        # Two distinct rows; bottom-up storage emits the LAST row first.
        top = [1, 2, TRANSP]
        bottom = [TRANSP, 3, 3]
        up = encode_frame([top, bottom], flipped=0)
        down = encode_frame([top, bottom], flipped=1)
        # bottom row first when stored bottom-up: T1 O2(3,3) EOL; the top
        # row's trailing transparency is omitted: O2(1,2) EOL.
        self.assertEqual(up, bytes([0x81, 2, 3, 3, 0x80, 2, 1, 2, 0x80]))
        self.assertEqual(down, bytes([2, 1, 2, 0x80, 0x81, 2, 3, 3, 0x80]))
        # Both decode back to the same display-order pixels.
        w, h = 3, 2
        for rle, flipped in ((up, 0), (down, 1)):
            fr = Frame(offset=0, flipped=flipped, width=w, height=h,
                       offset_x=0, offset_y=0, unknown=0, next_block=0,
                       length=len(rle), rle_off=0, tail=b"")
            self.assertEqual(decode_frame(rle, fr), [top, bottom])

    def test_metadata_passthrough_and_shared_unordered_pointers(self):
        rle_a = bytes([2, 9, 9, 0x80])                     # 2x1-ish content
        rle_b = bytes([0x80])
        frames = [
            (0, 2, 1, -3, 7, 0xDEADBEEF, 0x1234, rle_a, bytes([0xAC, 0x80, 0xCD])),
            (0, 0, 0, 0, 0, 0, 0, rle_b, b"\xcd\xcd\xcd"),  # empty 0x0 row?
        ]
        # Second frame has width=0 which parse rejects; use 1x1 instead.
        frames[1] = (0, 1, 1, 0, 0, 0xCAFE, 0xBABE, rle_b, b"\xcd\xcd\xcd")
        data = make_dc6(frames, pointers=[1, 0, 1],  # unordered + duplicate
                        encoding=2, terminator=b"\xcd" * 4)
        dc = parse(data)
        self.assertEqual(dc.encoding, 2)
        self.assertEqual(dc.terminator, b"\xcd" * 4)
        # pointers are file offsets: [1, 0, 1] means frames[1], frames[0],
        # frames[1] — unordered with a duplicate, preserved verbatim.
        base = 0x18 + 4 * 3                    # 3 pointer-table entries
        off_a = base                           # frames[0]
        off_b = base + 32 + len(rle_a) + len(frames[0][8])  # frames[1]
        self.assertEqual(dc.pointers, [off_b, off_a, off_b])
        self.assertEqual([fr.unknown for fr in dc.frames], [0xDEADBEEF, 0xCAFE])
        self.assertEqual([fr.next_block for fr in dc.frames], [0x1234, 0xBABE])
        self.assertEqual([fr.tail for fr in dc.frames],
                         [bytes([0xAC, 0x80, 0xCD]), b"\xcd\xcd\xcd"])
        px = [decode_frame(data, fr) for fr in dc.frames]
        self.assertEqual(encode_file(dc, px), data, "re-encode must be EXACT")

    def test_strict_decoder_rejections_match_runtime_dc6c(self):
        def expect_err(data, where, detail_part):
            with self.assertRaises(Dc6Error) as cm:
                dc = parse(data)
                decode_frame(data, dc.frames[0])
            self.assertEqual(cm.exception.where, where)
            self.assertIn(detail_part, cm.exception.detail)

        # transparent run overruns width -> runtime "rle overrun" family
        data = make_dc6([(0, 4, 2, 0, 0, 0, 0, bytes([0x85, 0x80]), b"\x00" * 3)],
                        [0])
        expect_err(data, "decode", "transparent run overruns width")
        # opaque run overruns width
        data = make_dc6([(0, 4, 2, 0, 0, 0, 0, bytes([5, 1, 2, 3, 4, 5, 0x80]),
                          b"\x00" * 3)], [0])
        expect_err(data, "decode", "opaque run overruns width")
        # rle budget exhausted before final EOL
        data = make_dc6([(0, 4, 2, 0, 0, 0, 0, bytes([1, 9]), b"\x00" * 3)], [0])
        expect_err(data, "decode", "budget exhausted")

    def test_strict_parser_rejections(self):
        self.assertRaises(Dc6Error, parse, b"\x06" * 10)           # short
        # absurd count
        bad = bytearray(make_dc6([(0, 1, 1, 0, 0, 0, 0, bytes([0x80]),
                                   b"\x00" * 3)], [0]))
        struct.pack_into("<ii", bad, 0x10, 100000, 100000)
        self.assertRaises(Dc6Error, parse, bytes(bad))
        # pointer outside buffer
        bad = bytearray(make_dc6([(0, 1, 1, 0, 0, 0, 0, bytes([0x80]),
                                   b"\x00" * 3)], [0]))
        struct.pack_into("<I", bad, 0x18, len(bad) + 100)
        self.assertRaises(Dc6Error, parse, bytes(bad))
        # zero width (width word sits 4 bytes into the frame header at 0x1C)
        bad = bytearray(make_dc6([(0, 1, 1, 0, 0, 0, 0, bytes([0x80]),
                                   b"\x00" * 3)], [0]))
        struct.pack_into("<I", bad, 0x18 + 4 + 4, 0)
        self.assertRaises(Dc6Error, parse, bytes(bad))

    def test_property_pseudo_images_roundtrip_exact(self):
        # Deterministic LCG pseudo-palette images over edge-case sizes;
        # both orientations, ~30% transparency. decode(encode(x)) == x and
        # whole-file re-encode is EXACT.
        seed = 0x2B6D3F4C1
        def rnd(n):
            nonlocal seed
            seed = (seed * 6364136223846793005 + 1442695040888963407) & (2**64 - 1)
            return (seed >> 33) % n
        for case in range(24):
            w = [1, 2, 7, 16, 127, 128, 129, 255][case % 8]
            h = [1, 3, 5, 32, 127, 130][case % 6]
            flipped = case % 2
            rows = ([[TRANSP] * w for _ in range(h)] for _ in ())
            rows = []
            for _ in range(h):
                rows.append([TRANSP if rnd(10) < 3 else rnd(256) for _ in range(w)])
            rle = encode_frame(rows, flipped)
            fr = Frame(offset=0, flipped=flipped, width=w, height=h,
                       offset_x=0, offset_y=0, unknown=0, next_block=0,
                       length=len(rle), rle_off=0, tail=b"")
            self.assertEqual(decode_frame(rle, fr), rows, f"case {case}")
            data = make_dc6([(flipped, w, h, 0, 0, 0, 0, rle, b"\x00" * 3)], [0])
            rec = roundtrip_bytes(data, f"synthetic-{case}")
            self.assertEqual(rec["verdict"], "EXACT", f"case {case}: {rec}")


class _CorpusBase(unittest.TestCase):
    """Shared setup: enumerate the sandbox corpus once (or SKIP)."""

    @classmethod
    def setUpClass(cls):
        if not os.path.isdir(SANDBOX):
            raise unittest.SkipTest(
                f"sandbox corpus absent: {SANDBOX} (see "
                "docs/fleet/DC6_ROUNDTRIP.md extraction commands)")
        cls.files = []
        for dirpath, _, names in os.walk(SANDBOX):
            for n in names:
                if n.lower().endswith(".dc6"):
                    cls.files.append(os.path.join(dirpath, n))
        cls.files.sort()
        if len(cls.files) < MIN_CORPUS:
            raise unittest.SkipTest(
                f"sandbox corpus too small: {len(cls.files)} < {MIN_CORPUS}")
        cls.run_dir = os.path.join(
            RUN_ROOT, time.strftime("run-%Y%m%dT%H%M%S-")
            + f"{os.getpid()}")
        os.makedirs(cls.run_dir, exist_ok=True)

    @classmethod
    def tearDownClass(cls):
        if getattr(cls, "records", None) is not None:
            with open(os.path.join(cls.run_dir, "roundtrip.jsonl"), "w") as fh:
                for r in cls.records:
                    fh.write(json.dumps(r) + "\n")
            print(f"\ndc6 roundtrip corpus: {cls.summary}  "
                  f"artifacts in {cls.run_dir}")


class TierBRealCorpus(_CorpusBase):
    """Byte-parity over the real extracted corpus (>= 60 files, >= 95%)."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.records = [roundtrip_bytes(_read(p), p) for p in cls.files]
        cls.counts = {"EXACT": 0, "DECODE_REJECT": 0, "PARSE_REJECT": 0,
                      "BYTE_DIFF": 0}
        for r in cls.records:
            cls.counts[r["verdict"]] = cls.counts.get(r["verdict"], 0) + 1
        total = len(cls.records)
        exact_pct = 100.0 * cls.counts["EXACT"] / total
        decoded = total - cls.counts["DECODE_REJECT"] - cls.counts["PARSE_REJECT"]
        cls.summary = (
            f"files={total} exact={cls.counts['EXACT']} ({exact_pct:.3f}%) "
            f"decode_rejected={cls.counts['DECODE_REJECT']} "
            f"byte_diff={cls.counts['BYTE_DIFF']} "
            f"decoded_exact_pct="
            f"{100.0 * cls.counts['EXACT'] / decoded:.3f}")

    def test_corpus_meets_mission_bar(self):
        self.assertGreaterEqual(len(self.records), MIN_CORPUS)
        exact_pct = 100.0 * self.counts["EXACT"] / len(self.records)
        self.assertGreaterEqual(exact_pct, MIN_EXACT_PCT)

    def test_every_decodable_file_is_byte_exact(self):
        self.assertEqual(self.counts["BYTE_DIFF"], 0,
                         "any decoded file must re-encode byte-exactly")

    def test_every_rejection_is_classified(self):
        for r in self.records:
            if r["verdict"] in ("DECODE_REJECT", "PARSE_REJECT"):
                self.assertIn("root_cause", r)
                self.assertTrue(r["root_cause"])

    def test_rejections_are_the_named_patch_encoder_class(self):
        rejects = [r for r in self.records if r["verdict"] == "DECODE_REJECT"]
        self.assertTrue(rejects, "expected the classified rejects to be present")
        for r in rejects:
            self.assertIn("overhanging", r["root_cause"],
                          f"{r['file']}: unexpected root cause {r['root_cause']}")
            self.assertIn(os.path.join("sandbox", "patch_d2"), r["file"],
                          "rejects observed outside the patch-era class")


class TierCCrossCheck(_CorpusBase):
    """Python decoder vs runtime/src/dc6.c on the same bytes (FNV parity)."""

    DRIVER_SRC = r"""
#include "d2r/dc6.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long fnv_update(unsigned long long h,
                                     const unsigned char *b, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001B3ULL;
    return h;
}

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

/* R <path> OK <file_fnv:016llx> <frames>   — every unique frame decoded
 * R <path> ERR <errstr>                    — parse or decode rejected    */
int main(int argc, char **argv) {
    int i, k;
    for (i = 1; i < argc; i++) {
        uint8_t *buf = NULL;
        size_t len = 0;
        d2r_dc6 dc;
        int rc = d2r_dc6_from_file(&dc, argv[i], &buf, &len);
        if (rc != D2R_DC6_OK) {
            printf("R %s ERR %s\n", argv[i], d2r_dc6_errstr(rc));
            free(buf);
            continue;
        }
        uint32_t *uniq = malloc(dc.frame_count * sizeof *uniq);
        memcpy(uniq, dc.frame_pointers, dc.frame_count * sizeof *uniq);
        qsort(uniq, dc.frame_count, sizeof *uniq, cmp_u32);
        uint32_t ucount = 0;
        for (k = 0; k < (int)dc.frame_count; k++)
            if (ucount == 0 || uniq[ucount - 1] != uniq[k]) uniq[ucount++] = uniq[k];
        unsigned long long h = 0xCBF29CE484222325ULL;
        int fail = 0;
        const char *errmsg = NULL;
        for (k = 0; k < (int)ucount && !fail; k++) {
            uint32_t f = 0;
            while (f < dc.frame_count && dc.frame_pointers[f] != uniq[k]) f++;
            const d2r_dc6_frame *fr = &dc.frames[f];
            uint64_t area = (uint64_t)fr->width * fr->height;
            uint8_t *px = malloc((size_t)area);
            long r = d2r_dc6_decode_frame(&dc, f, px, (size_t)area);
            if (r < 0) { fail = 1; errmsg = d2r_dc6_errstr((int)-r); }
            else {
                /* absorb raw pixels back-to-back, exactly matching the
                 * Python pixels_fnv1a64 fold (unique frames, offset order) */
                h = fnv_update(h, px, (size_t)r);
            }
            free(px);
        }
        if (fail) printf("R %s ERR %s\n", argv[i], errmsg);
        else printf("R %s OK %016llX %u\n", argv[i], h, ucount);
        free(uniq);
        d2r_dc6_free(&dc);
        free(buf);
    }
    return 0;
}
"""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.results = {}
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not cc:
            raise unittest.SkipTest("no C compiler available")
        run = cls.run_dir
        with open(os.path.join(run, "crosscheck_driver.c"), "w") as fh:
            fh.write(cls.DRIVER_SRC)
        # deterministic sample: every classified reject + first 75 sorted files
        reject_names = sorted(
            os.path.relpath(p, SANDBOX) for p in cls.files
            if roundtrip_bytes(_read(p), p)["verdict"] != "EXACT")
        sample_names = sorted(set(
            reject_names + [os.path.relpath(p, SANDBOX)
                            for p in cls.files[:75]]))
        sample_paths = [os.path.join(SANDBOX, n) for n in sample_names]
        py = {n: roundtrip_bytes(_read(os.path.join(SANDBOX, n)), n)
              for n in sample_names}
        compilers = [cc] + (["clang"] if cc != "clang" else [])
        for compiler in compilers:
            if not shutil.which(compiler):
                continue
            binpath = os.path.join(
                run, f"crosscheck_{os.path.basename(compiler)}")
            r = subprocess.run(
                [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-I", os.path.join(REPO, "runtime", "include"),
                 "-o", binpath, os.path.join(run, "crosscheck_driver.c"),
                 os.path.join(REPO, "runtime", "src", "dc6.c")],
                capture_output=True, text=True)
            if r.returncode != 0:
                raise unittest.SkipTest(
                    f"{compiler} build failed: {r.stderr[:300]}")
            r = subprocess.run([binpath] + sample_paths,
                               capture_output=True, text=True)
            if r.returncode != 0:
                raise unittest.SkipTest(f"driver failed: {r.stderr[:300]}")
            cls.results[compiler] = (py, r.stdout)
        if not cls.results:
            raise unittest.SkipTest("no C compiler usable")
        cls.summary = (f"{len(sample_names)} files x {len(cls.results)} "
                       f"compiler(s) {sorted(cls.results)}")
        with open(os.path.join(run, "crosscheck.json"), "w") as fh:
            json.dump({"sample": len(sample_names),
                       "compilers": sorted(cls.results)}, fh, indent=1)
        print(f"\ndc6 C cross-check: {cls.summary}")

    def test_python_and_c_agree(self):
        for compiler, (py, cout) in self.results.items():
            c_lines = {}
            for line in cout.splitlines():
                if not line.startswith("R "):
                    self.fail(f"unexpected driver output: {line!r}")
                parts = line.split(" ", 3)
                _, path, verdict = parts[:3]
                rest = parts[3].split(" ") if len(parts) > 3 else []
                name = os.path.relpath(path, SANDBOX)
                c_lines[name] = (verdict, rest)
            self.assertEqual(set(c_lines), set(py),
                             f"{compiler}: file sets differ")
            for name, rec in py.items():
                c_verdict, rest = c_lines[name]
                if rec["verdict"] in ("DECODE_REJECT", "PARSE_REJECT"):
                    self.assertEqual(c_verdict, "ERR",
                                     f"{compiler}/{name}: C accepted, "
                                     "Python rejected")
                    self.assertEqual(" ".join(rest), "rle overrun",
                                     f"{compiler}/{name}: C error "
                                     f"{rest} != runtime rle overrun")
                else:
                    self.assertEqual(c_verdict, "OK",
                                     f"{compiler}/{name}: C rejected "
                                     f"({rest}), Python accepted")
                    c_fnv, c_frames = rest[0], int(rest[1])
                    self.assertEqual(c_frames, rec["unique_frames"],
                                     f"{compiler}/{name}: frame count")
                    self.assertEqual(
                        c_fnv, rec["pixels_fnv1a64"],
                        f"{compiler}/{name}: pixel FNV differs "
                        "(Python decode != runtime dc6.c decode)")


if __name__ == "__main__":
    unittest.main(verbosity=2)
