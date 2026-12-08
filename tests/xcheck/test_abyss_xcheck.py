#!/usr/bin/env python3
"""Synthetic valid-format regressions; no Blizzard bytes or GPL source."""
from __future__ import annotations
import importlib.util
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
import zlib

sys.dont_write_bytecode = True  # Keep imported reference/tool caches out of shared paths.

ROOT = Path(__file__).resolve().parents[2]
def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

mpq = load("mpq", ROOT / "tools/mpq.py")
driver = load("abyss_driver", ROOT / "tools/xcheck/abyss_xcheck.py")


def encrypt(data, key):
    words = struct.unpack("<" + "I" * (len(data) // 4), data)
    out = []
    seed = 0xEEEEEEEE
    table = mpq.crypt_table()
    for word in words:
        seed = (seed + table[0x400 + (key & 255)]) & 0xFFFFFFFF
        out.append(word ^ ((key + seed) & 0xFFFFFFFF))
        key = (((~key << 21) + 0x11111111) | (key >> 11)) & 0xFFFFFFFF
        seed = (word + seed + (seed << 5) + 3) & 0xFFFFFFFF
    return struct.pack("<" + "I" * len(out), *out)


def archive(path, payload, single=False, compressed=None):
    name = "test.bin"
    slots = 8
    offset = 32 + slots * 16 + 16
    hashes = [(0xFFFFFFFF,) * 4 for _ in range(slots)]
    hashes[mpq.hash_string(name, 0) % slots] = (mpq.hash_string(name, 1), mpq.hash_string(name, 2), 0, 0)
    table = b"".join(struct.pack("<4I", *h) for h in hashes)
    stored = payload if compressed is None else struct.pack("<2I", 8, 8 + len(compressed)) + compressed
    flags = 0x80000000 | (0x1000000 if single else 0) | (0x200 if compressed is not None else 0)
    block = struct.pack("<4I", offset, len(stored), len(payload), flags)
    header = struct.pack("<4sIIHHIIII", b"MPQ\x1a", 32, offset + len(stored), 0, 0, 32, 32 + slots * 16, slots, 1)
    path.write_bytes(header + encrypt(table, mpq.hash_string("(hash table)", 3)) +
                     encrypt(block, mpq.hash_string("(block table)", 3)) + stored)
    return name


def archive_multi(path, specs):
    """Small uncompressed multi-member archive plus a (listfile) for enum.

    specs: [(name, payload), ...]; returns the member names.
    """
    slots = 8
    table_off = 32 + slots * 16
    pos = table_off + len(specs) * 16
    hashes = [(0xFFFFFFFF,) * 4 for _ in range(slots)]
    blocks = []
    for index, (name, payload) in enumerate(specs):
        blocks.append(struct.pack("<4I", pos, len(payload), len(payload), 0x80000000))
        slot = mpq.hash_string(name, 0) % slots
        while hashes[slot][0] != 0xFFFFFFFF:
            slot = (slot + 1) % slots
        hashes[slot] = (mpq.hash_string(name, 1), mpq.hash_string(name, 2), 0, index)
        pos += len(payload)
    header = struct.pack("<4sIIHHIIII", b"MPQ\x1a", 32, pos, 0, 0, 32, table_off, slots, len(specs))
    path.write_bytes(header +
                     encrypt(b"".join(struct.pack("<4I", *h) for h in hashes), mpq.hash_string("(hash table)", 3)) +
                     encrypt(b"".join(blocks), mpq.hash_string("(block table)", 3)) +
                     b"".join(payload for _, payload in specs))
    return [name for name, _ in specs]


def dc6(flipped):
    # Two distinguishable literal rows in a valid two-by-two frame.
    encoded = bytes([2, 1, 2, 128, 2, 3, 4, 128])
    head = struct.pack("<6I", 6, 1, 0, 0xEEEEEEEE, 1, 1)
    frame = struct.pack("<8I", flipped, 2, 2, 0, 0, 0, 28 + 32 + len(encoded) + 3, len(encoded))
    return head + struct.pack("<I", 28) + frame + encoded + b"\xee" * 3


def dc6_tall(flipped, rows=((1, 2), (3, 4), (5, 6)), corrupt=False):
    """Authored asymmetric 2x3 frame (width 2, height 3).

    Rows are stored in the orientation the flag declares (top-down for
    flipped=1, bottom-up for flipped=0), so every variant encodes the SAME
    image; only the oracle's ability to verify it differs. With corrupt=True
    the first stored row opens with an opaque run of 16 pixels on a
    width-2 canvas: the file still parses, but the native RLE decode must
    fail. No Blizzard bytes or GPL source.
    """
    encoded = bytearray()
    for row in (rows if flipped else reversed(rows)):
        if corrupt:
            encoded += bytes([0x10, 1, 0x80])  # run of 16 overruns width 2
            corrupt = False
            continue
        encoded += bytes([2, row[0], row[1], 0x80])
    head = struct.pack("<6I", 6, 1, 0, 0xEEEEEEEE, 1, 1)
    frame = struct.pack("<8I", flipped, 2, 3, 0, 0, 0, 28 + 32 + len(encoded) + 3, len(encoded))
    return head + struct.pack("<I", 28) + frame + bytes(encoded) + b"\xee" * 3


class Synthetic(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        driver.BUILD.mkdir(parents=True, exist_ok=True)
        cls.out = Path(tempfile.mkdtemp(prefix="synthetic-", dir=driver.BUILD))
        binary = os.environ.get("ABYSS_XCHECK_BINARY")
        cls.binary = Path(binary).resolve() if binary else driver.build(cls.out / "compiler", os.environ.get("CC", "gcc"))

    def check(self, payload, kind="raw", expected=0, single=False, compressed=None):
        path = self.out / (self.id().split(".")[-1] + ".mpq")
        name = archive(path, payload, single, compressed)
        p = subprocess.run([str(self.binary), str(path), name, kind], capture_output=True, text=True, timeout=15)
        self.assertEqual(p.returncode, expected, p.stderr)
        if not expected:
            self.assertEqual(json.loads(p.stdout)["bytes"], len(payload))
        return p

    def test_stored_multisector(self):
        self.check(bytes(range(256)) * 8)

    def test_zlib_sector(self):
        data = b"portable native format check " * 12
        self.check(data, compressed=b"\x02" + zlib.compress(data))

    def test_pkware_sector(self):
        # Public blast/DCL example already documented in runtime/src/mpq.c.
        self.check(b"AIAIAIAIAIAIA", compressed=bytes.fromhex("08 00 04 82 24 25 8f 80 7f"))

    def test_dc6_bottom_up(self):
        self.check(dc6(0), "dc6")

    def test_dc6_asymmetric_2x3_unflipped_passes(self):
        # The oracle reproduces bottom-up decoding: a real differential pass.
        self.check(dc6_tall(0), "dc6")

    def test_dc6_flip_classified_unsupported_not_pass(self):
        # Oracle gap, not a native bug: upstream never reads the flipped
        # flag, so flipped frames are runner-classified unsupported (exit 4),
        # never a pass, with the raw frame diagnostic preserved.
        p = self.check(dc6(1), "dc6", 4)
        self.assertIn("flip=1", p.stderr)
        self.assertIn("UNSUPPORTED DC6 flipped frame", p.stderr)
        self.assertEqual(p.stdout, "")

    def test_dc6_asymmetric_2x3_flipped_unsupported(self):
        # Every row is distinct, so the mirrored decode cannot coincide with
        # the native one; only the middle row of 3 maps onto itself, giving
        # exactly 4 differing pixels.
        p = self.check(dc6_tall(1), "dc6", 4)
        self.assertIn("frame=0 flip=1 diff=4/6", p.stderr)
        self.assertIn("UNSUPPORTED DC6 flipped frame", p.stderr)
        self.assertEqual(p.stdout, "")

    def test_dc6_flipped_symmetric_still_never_pass(self):
        # Vertically symmetric image: both orientations coincide pixel-exact
        # (diff=0), yet the flipped comparison still classifies unsupported —
        # a coincidence proves nothing about flipped handling.
        p = self.check(dc6_tall(1, rows=((1, 2), (3, 4), (1, 2))), "dc6", 4)
        self.assertIn("diff=0/6", p.stderr)
        self.assertIn("UNSUPPORTED DC6 flipped frame", p.stderr)

    def test_dc6_flipped_malformed_native_decode_fails(self):
        # Native decode is validated BEFORE any unsupported classification:
        # a flipped file the native decoder rejects stays a failure (exit 2),
        # never an oracle-gap exit 4 and never a pass.
        p = self.check(dc6_tall(1, corrupt=True), "dc6", 2)
        self.assertIn("native=rle overrun", p.stderr)
        self.assertIn("MISMATCH native DC6 decode", p.stderr)
        self.assertNotIn("UNSUPPORTED", p.stderr)

    def test_single_unit_reports_upstream_gap(self):
        p = self.check(b"valid single unit", expected=255, single=True)
        self.assertIn("Single unit loads", p.stderr)

    def test_palette_channel_and_alpha_normalization(self):
        self.check(bytes(range(256)) * 3, "pal")

    def test_font_layout(self):
        records = []
        for code, frame in [(63, 0), (65, 1)]:
            r = bytearray(14)
            struct.pack_into("<H", r, 0, code)
            r[3], r[4] = 6, 12
            struct.pack_into("<H", r, 8, frame)
            records.append(r)
        self.check(b"Woo!\1" + bytes(7) + b"".join(records), "font")

    def test_classify_exit_codes(self):
        self.assertEqual(driver.classify(0), "pass")
        self.assertEqual(driver.classify(4), "unsupported")
        for code in (2, 3, 255):
            self.assertEqual(driver.classify(code), "fail")
        self.assertNotEqual(driver.classify(4), "pass")

    def test_non_woo_font_reports_unsupported(self):
        # Runner-classified unsupported: exit 4, diagnostic, no measurement JSON.
        p = self.check(bytes(32), "font", 4)
        self.assertIn("UNSUPPORTED", p.stderr)
        self.assertEqual(p.stdout, "")

    def test_run_counts_unsupported_separately_not_as_pass(self):
        specs = [("(listfile)", b"(listfile)\r\ndata\\font\\odd.tbl\r\n"),
                 ("data\\font\\odd.tbl", b"NOPE" + bytes(28))]
        path = self.out / (self.id().split(".")[-1] + ".mpq")
        archive_multi(path, specs)
        out = Path(tempfile.mkdtemp(prefix="run-classify-", dir=driver.BUILD))
        summary = driver.run(self.binary, [path], out, limit=10, timeout=15)
        self.assertEqual(summary["outcomes"].get("raw_pass"), 1)
        self.assertEqual(summary["outcomes"].get("font_unsupported"), 1)
        self.assertNotIn("font_pass", summary["outcomes"])
        self.assertNotIn("font_fail", summary["outcomes"])
        self.assertEqual(summary["failures"], [])
        self.assertEqual(len(summary["unsupported"]), 1)
        self.assertIn("UNSUPPORTED", summary["unsupported"][0]["stderr"])
        self.assertEqual(summary["unsupported"][0]["outcome"], "unsupported")

    def test_wav_pcm16(self):
        data = io.BytesIO()
        with wave.open(data, "wb") as w:
            w.setparams((2, 2, 22050, 0, "NONE", "not compressed"))
            w.writeframes(struct.pack("<8h", -32768, 32767, -1, 1, 0, 200, -200, 0))
        self.check(data.getvalue(), "wav")


if __name__ == "__main__":
    unittest.main(verbosity=2)
