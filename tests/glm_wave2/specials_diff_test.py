#!/usr/bin/env python3
"""specials_diff_test.py — byte-diff the pixel-identical DT1 pair
(wave 44 glm2-specials-diff lane).

The DT1 full sweep (docs/fleet/DT1_PIXEL_TIER.md, "Full-sweep addendum")
found that d2exp's tiles/ACT4/Expansion/specials.dt1 and
tiles/expansion/specials.dt1 decode pixel-identical (37 tiles, 252,173
px, fnv_all cef3f26f, ppm0 5be5f891, sha256-identical 817,152-byte C
decoder canvases in run full-20261008-134604-8dc4793e) yet have
DIFFERENT file sha256. This suite reproduces the byte-level facts and
pins the classification:

  * same size, 314,149 B; exactly THREE differing bytes in the whole
    file: 0x9c8, 0xa28, 0xa88 (ACT4/Expansion byte 0x08 vs expansion
    byte 0x01);
  * each lands in the low byte of the tile-record `type` i32 (96-byte
    record offset 0x14) of consecutive floor tiles 23/24/25 (style 40,
    sequence 14/13/12): type 8 vs type 1;
  * EVERYTHING decode-relevant is byte-identical: the 276-byte v7.6
    header (version 7.6, tile_count 37 @0x10c, body 0x114 @0x110), all
    other tile-record fields, all 757 block headers (x/y/grids/format/
    length/offset) and all 757 block payloads, plus the 212 trailing
    bytes after the last payload.

runtime/src/dt1.c reads `type` into d2r_dt1_tile.type and never uses it
in decode or placement (the decode keys off block x/y/format/length/
data and tile width), so identical decode-relevant bytes FORCE
bit-identical decodes — which is exactly what the C decoder produced.
Classification: gameplay-metadata divergence between two in-archive
copies; NOT header timestamps (header identical), NOT trailing padding
(the 212 trailing bytes are identical; diffs are mid-file), NOT an
encoding variant (same v7.6 layout, same payloads byte-for-byte).

Dedup consequence (docs/fleet/SPECIALS_DIFF.md): byte-level sha256
dedup cannot merge this pair (bytes differ); a decode/canvas-level
cache can. If the runtime ever starts consuming `type`, the two copies
are not interchangeable — treat it as part of semantic identity.

Skips cleanly when the sweep extract is absent. Python stdlib only;
read-only over build/glm2-asset-sweep/ (never writes there).
"""
from __future__ import annotations

import hashlib
import os
import struct
import unittest

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SWEEP = os.path.join(REPO, "build/glm2-asset-sweep/files")
PATH_A = os.path.join(SWEEP, "d2exp/data/global/tiles/ACT4/Expansion/specials.dt1")
PATH_B = os.path.join(SWEEP, "d2exp/data/global/tiles/expansion/specials.dt1")
PATH_LAVA = os.path.join(SWEEP, "d2data/data/global/tiles/ACT4/Lava/specials.dt1")

# Facts established by this lane (docs/fleet/SPECIALS_DIFF.md); pinned so
# any regression in the extract or the analysis is loud.
SIZE = 314_149
SHA_A = "12c52880e439f22b8ecde073cc11110f322d2b9b2e25aa307aab355bf1142516"
SHA_B = "7cbd7a7efed9ef182aa78b7c5d22f5da40f491ba0b07e54dac188f950a5002e8"
DIFF_OFFSETS = (0x9C8, 0xA28, 0xA88)
TYPE_TILE_IDS = (23, 24, 25)          # record holding each diff
TRIO = {23: dict(orient=1, h=-288, w=96, style=40, seq=14, blocks=22),
        24: dict(orient=1, h=-320, w=160, style=40, seq=13, blocks=24),
        25: dict(orient=1, h=-224, w=160, style=40, seq=12, blocks=11)}
N_TILES = 37
BODY = 0x114                           # tile-header region start == header size
N_BLOCKS = 757
TRAILING = 212                         # bytes after the last block payload
# C-decoder evidence from the pixel tier (documented, not re-run here):
# run full-20261008-134604-8dc4793e rows 179/268: fnv_all cef3f26f,
# ppm0 5be5f891, canvas 817,152 B, canvases sha256-identical.

HAVE_FILES = all(os.path.isfile(p) for p in (PATH_A, PATH_B))


def slurp(path):
    with open(path, "rb") as f:
        return f.read()


def parse_v76(d):
    """Minimal read-only v7.6 structural parse (same layout dt1.c uses)."""
    major, minor = struct.unpack_from("<ii", d, 0)
    tile_count, = struct.unpack_from("<i", d, 0x10C)   # 8 version + 260 opaque
    body, = struct.unpack_from("<I", d, 0x110)
    tiles = []
    for i in range(tile_count):
        t0 = body + 96 * i
        rec = struct.unpack_from("<24i", d, t0)
        block_ptr, _bh_size, block_count = struct.unpack_from("<3i", d, t0 + 72)
        blocks = []
        for b in range(block_count):
            x, y, _pad, grids, fmt, length, foff = struct.unpack_from(
                "<hhHIhii", d, block_ptr + 20 * b)
            start = block_ptr + foff
            blocks.append(dict(x=x, y=y, grids=grids, fmt=fmt, length=length,
                               start=start, end=start + length))
        tiles.append(dict(t0=t0, rec=rec, block_ptr=block_ptr, blocks=blocks))
    return major, minor, tile_count, body, tiles


@unittest.skipUnless(HAVE_FILES, "sweep extract (build/glm2-asset-sweep/) absent")
class TestSpecialsDiff(unittest.TestCase):
    def setUp(self):
        self.a = slurp(PATH_A)
        self.b = slurp(PATH_B)

    # -- locating + whole-file facts -----------------------------------
    def test_pair_located_same_size_different_sha256(self):
        self.assertEqual(len(self.a), SIZE, "ACT4/Expansion size changed")
        self.assertEqual(len(self.b), SIZE, "expansion size changed")
        self.assertEqual(hashlib.sha256(self.a).hexdigest(), SHA_A)
        self.assertEqual(hashlib.sha256(self.b).hexdigest(), SHA_B)
        self.assertNotEqual(SHA_A, SHA_B)  # the sweep's dedupe key separates them

    def test_exactly_three_differing_bytes(self):
        diffs = [i for i in range(len(self.a)) if self.a[i] != self.b[i]]
        self.assertEqual(diffs, list(DIFF_OFFSETS))
        for i in DIFF_OFFSETS:  # ACT4/Expansion carries 8 where expansion has 1
            self.assertEqual(self.a[i], 0x08)
            self.assertEqual(self.b[i], 0x01)

    # -- classification: what the diffs are NOT ------------------------
    def test_file_header_identical_no_timestamps(self):
        """276-byte v7.6 header (version, opaque region, count, body): equal."""
        ma, ia, ca, ba, _ = parse_v76(self.a)
        mb, ib, cb, bb, _ = parse_v76(self.b)
        self.assertEqual((ma, ia, ca, ba), (7, 6, N_TILES, BODY))
        self.assertEqual((mb, ib, cb, bb), (7, 6, N_TILES, BODY))
        self.assertEqual(self.a[:BODY], self.b[:BODY])

    def test_trailing_padding_identical(self):
        """The 212 bytes after the last block payload are NOT the difference."""
        _, _, _, _, tiles = parse_v76(self.a)
        last_end = max(blk["end"] for t in tiles for blk in t["blocks"])
        self.assertEqual(len(self.a) - last_end, TRAILING)
        self.assertEqual(self.a[last_end:], self.b[last_end:])
        # diffs sit strictly inside the decode-relevant region, not the trailer
        self.assertLess(DIFF_OFFSETS[-1], last_end)

    def test_not_an_encoding_variant(self):
        """Same v7.6 layout AND identical block headers + payloads."""
        _, _, _, _, ta = parse_v76(self.a)
        _, _, _, _, tb = parse_v76(self.b)
        n_blocks = 0
        for ra, rb in zip(ta, tb):
            self.assertEqual(ra["block_ptr"], rb["block_ptr"])
            self.assertEqual(len(ra["blocks"]), len(rb["blocks"]))
            for pa_, pb_ in zip(ra["blocks"], rb["blocks"]):
                self.assertEqual(pa_, pb_)          # x/y/grids/format/length/offsets
                self.assertEqual(self.a[pa_["start"]:pa_["end"]],
                                 self.b[pb_["start"]:pb_["end"]])  # payload bytes
                n_blocks += 1
        self.assertEqual(n_blocks, N_BLOCKS)

    # -- classification: what the diffs ARE ----------------------------
    def test_diffs_are_type_field_of_tiles_23_24_25(self):
        _, _, _, body, ta = parse_v76(self.a)
        _, _, _, _, tb = parse_v76(self.b)
        for off, tid in zip(DIFF_OFFSETS, TYPE_TILE_IDS):
            self.assertTrue(body <= off < body + 96 * N_TILES, hex(off))
            self.assertEqual((off - body) // 96, tid)
            self.assertEqual((off - body) % 96, 0x14)  # the `type` i32 low byte
            self.assertEqual(ta[tid]["rec"][5], 8)     # ACT4/Expansion: type 8
            self.assertEqual(tb[tid]["rec"][5], 1)     # expansion: type 1
        for tid, meta in TRIO.items():                 # trio identity pinned
            ra, rb = ta[tid]["rec"], tb[tid]["rec"]
            self.assertEqual((ra[0], ra[2], ra[3], ra[6], ra[7]),
                             (meta["orient"], meta["h"], meta["w"],
                              meta["style"], meta["seq"]))
            self.assertEqual(rb[0], ra[0])             # orientation equal too
        # every OTHER tile record: fully identical, including type
        for i, (ra, rb) in enumerate(zip(ta, tb)):
            if i in TYPE_TILE_IDS:
                continue
            self.assertEqual(ra["rec"], rb["rec"], f"tile {i}")

    def test_type_unused_by_decode_so_pixels_identical(self):
        """Structural pixel-identity proof: the decoder reads everything else
        identically, and dt1.c never branches on type in decode/placement
        (t->type is exposed raw). With all decode-relevant bytes equal, any
        deterministic decode is bit-identical — matching the C run's
        sha256-equal canvases (fnv_all cef3f26f, documented above)."""
        _, _, _, _, ta = parse_v76(self.a)
        _, _, _, _, tb = parse_v76(self.b)
        self.assertEqual(len(ta), len(tb))
        for i, (ra, rb) in enumerate(zip(ta, tb)):
            for fld in ("block_ptr", "blocks"):
                self.assertEqual(ra[fld], rb[fld], f"tile {i} {fld}")

    def test_d2data_lava_specials_is_a_different_tileset(self):
        """Guard against confusing the pair with d2data's ACT4/Lava file."""
        if not os.path.isfile(PATH_LAVA):
            self.skipTest("d2data extract absent")
        lava = slurp(PATH_LAVA)
        self.assertNotEqual(len(lava), SIZE)  # 237,020 B, 18 tiles, own fnv


if __name__ == "__main__":
    unittest.main(verbosity=2)
