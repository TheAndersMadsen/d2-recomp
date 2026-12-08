#!/usr/bin/env python3
"""Synthetic CLI/decoder checks for tools/mapview.py; no game assets required.

Covers the input-path error contract (missing/unreadable/truncated inputs exit
non-zero with a one-line stderr message, never a traceback; usage errors exit
2), the DT1/DS1 decoders on hand-built fixtures, and the isometric compositor.
All outputs go to unique per-run dirs under gitignored build/w15-mapview/.

Run: python3 tests/test_mapview.py
"""
from __future__ import annotations

import contextlib
import hashlib
import importlib.util
import io
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("mapview", REPO / "tools" / "mapview.py")
mapview = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(mapview)

MAPVIEW = REPO / "tools" / "mapview.py"
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"

# build/ds1_test FILE mode hashes (wall, orient) streams interleaved; this
# fixture pins that order (regressed once: walls-then-orients gave 8bb35653).
V2_GOLDEN_LAYERHASH = 0x363063E5


# ----------------------------------------------------------------------
# synthetic fixture builders
# ----------------------------------------------------------------------
def dt1_rle_tile(width=32, height=32):
    """One RLE floor tile (orientation 0, style 0, seq 0) as (header-ish
    bytes, expected decoded indices)."""
    row = bytes([(x * 7 + 3) & 0xFF for x in range(width)])
    enc = b""
    expect = b""
    for _ in range(height):
        enc += bytes((0, width)) + row + b"\0\0"  # run, then end-of-row
        expect += row
    tile = struct.pack("<ihhiii", 0, 0, 0, -height, width, 0)  # orientation,
    # roof_height, material, height (negative=floor), width, pad @16
    tile += struct.pack("<iiii", 0, 0, 0, 0)  # type/style/seq/rarity @20
    tile += b"\0" * 4  # @36..39
    tile += b"\0" * 25  # subtile flags @40
    tile += b"\0" * 7  # @65..71
    bh_ptr = 276 + 96
    tile += struct.pack("<iii", bh_ptr, 1, 1)  # bh_ptr, bh_size, nblocks @72
    tile += b"\0" * 12  # @84..95
    assert len(tile) == 96, len(tile)
    block = struct.pack("<hh", 0, 0)  # x@0, y@2
    block += b"\0\0"  # @4..5
    block += bytes((32, 32))  # gridX@6, gridY@7
    block += struct.pack("<h", 0)  # format (0 = RLE) @8
    block += struct.pack("<i", len(enc))  # length @10
    block += b"\0\0"  # @14..15
    block += struct.pack("<i", 20)  # file offset relative to bh_ptr @16
    assert len(block) == 20
    header = struct.pack("<ii", 7, 6) + b"\0" * 260 + struct.pack("<ii", 1, 276)
    return header + tile + block + enc, expect


def dt1_iso_tile(width=32, height=32):
    """One isometric tile as (bytes, expected 256 encoded bytes)."""
    enc = bytes((i * 37 + 11) & 0xFF for i in range(256))
    tile = struct.pack("<ihhiii", 0, 0, 0, -height, width, 0)
    tile += struct.pack("<iiii", 0, 0, 1, 0)  # seq=1 -> distinct key
    tile += b"\0" * 4 + b"\0" * 25 + b"\0" * 7
    bh_ptr = 276 + 96
    tile += struct.pack("<iii", bh_ptr, 1, 1)
    tile += b"\0" * 12
    assert len(tile) == 96
    block = struct.pack("<hh", 0, 0)
    block += b"\0\0" + bytes((32, 32))
    block += struct.pack("<h", 1)  # format 1 = isometric
    block += struct.pack("<i", 256)
    block += b"\0\0" + struct.pack("<i", 20)
    assert len(block) == 20
    header = struct.pack("<ii", 7, 6) + b"\0" * 260 + struct.pack("<ii", 1, 276)
    return header + tile + block + enc, enc


def write(path: Path, data: bytes) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return path


def ds1_v2(w=2, h=2, floor_word=0x00000001):
    """Version 2: fixed 5-stream schema wall,floor,orient,subst,shadow."""
    out = struct.pack("<iii", 2, w - 1, h - 1)
    for stream in range(5):
        for _ in range(w * h):
            out += struct.pack("<I", floor_word if stream == 1 else 0)
    return out


def ds1_v18(w=2, h=2, nobjects=1, nnpcs=1, npaths=1, subst_type=0, name=b"a\\b.dt1"):
    """Version 18: files, act, subst, wall+orient, floor, shadow, objects,
    (subgroups when subst), npcs with paths+action."""
    out = struct.pack("<iiii", 18, w - 1, h - 1, 0)  # version, size, act
    out += struct.pack("<i", subst_type)
    out += struct.pack("<i", 1) + name + b"\0"
    out += struct.pack("<ii", 1, 1)  # walls, floors
    for _ in range(4 * w * h):  # wall, orient, floor, shadow streams
        out += struct.pack("<I", 0)
    out += struct.pack("<i", nobjects)
    for i in range(nobjects):
        out += struct.pack("<iiiii", i, i, 1, 1, 0)
    if subst_type in (1, 2):
        out += struct.pack("<i", 0)  # v18 unknown2
        out += struct.pack("<i", 1) + struct.pack("<iiiii", 0, 0, 1, 1, 0)
    out += struct.pack("<i", nnpcs)
    for _ in range(nnpcs):
        out += struct.pack("<iii", npaths, 1, 1)
        for _ in range(npaths):
            out += struct.pack("<iii", 1, 1, 0)  # x, y, action
    return out


# ----------------------------------------------------------------------
# harness
# ----------------------------------------------------------------------
class MapviewTestBase(unittest.TestCase):
    def setUp(self):
        BUILD_ROOT = REPO / "build" / "w15-mapview"
        BUILD_ROOT.mkdir(parents=True, exist_ok=True)
        tmp = tempfile.mkdtemp(prefix="run-", dir=BUILD_ROOT)
        self.addCleanup(shutil.rmtree, tmp, ignore_errors=True)
        self.dir = Path(tmp)

    def assert_input_error(self, argv, needle):
        code, err, _ = self.run_main(argv)
        self.assertTrue(code, f"expected non-zero exit for {argv[0]}")
        message = code if isinstance(code, str) else err
        self.assertIn(needle, message)
        self.assertNotIn("Traceback", message + err)

    def run_main(self, argv):
        err, out = io.StringIO(), io.StringIO()
        code = None
        with contextlib.redirect_stderr(err), contextlib.redirect_stdout(out):
            try:
                mapview.main(argv)
            except SystemExit as e:
                code = e.code
        return code, err.getvalue(), out.getvalue()

    def run_cli(self, *argv):
        return subprocess.run([sys.executable, str(MAPVIEW), *argv],
                              capture_output=True, text=True, cwd=REPO)

    @staticmethod
    def png_dims(path: Path):
        raw = path.read_bytes()
        assert raw[:8] == PNG_MAGIC, "not a PNG"
        return struct.unpack_from(">II", raw, 16)


class DecoderTests(MapviewTestBase):
    def test_rle_tile_decodes_to_expected_indices(self):
        blob, expect = dt1_rle_tile()
        path = write(self.dir / "t.dt1", blob)
        dt1 = mapview.dt1_parse(mapview.read_bytes(str(path)))
        canvas = mapview.dt1_tile_canvas(dt1["tiles"][0])
        self.assertIsNotNone(canvas)
        w, h, yoff, idx = canvas
        self.assertEqual((w, h, yoff), (32, 32, 0))
        self.assertEqual(idx, expect)
        self.assertEqual(mapview.fnv1a(idx), mapview.fnv1a(expect))

    def test_iso_tile_decodes_diamond(self):
        blob, enc = dt1_iso_tile()
        path = write(self.dir / "iso.dt1", blob)
        dt1 = mapview.dt1_parse(mapview.read_bytes(str(path)))
        w, h, yoff, idx = mapview.dt1_tile_canvas(dt1["tiles"][0])
        self.assertEqual((w, h), (32, 32))
        # independent expectation from the documented row geometry
        expected = bytearray(32 * 32)
        pos = 0
        for row in range(15):
            for k in range(mapview.NBPIX[row]):
                expected[row * 32 + mapview.XJUMP[row] + k] = enc[pos]
                pos += 1
        self.assertEqual(pos, 256)
        self.assertEqual(idx, bytes(expected))

    def test_v2_ds1_layerhash_golden(self):
        d = mapview.ds1_parse(ds1_v2(2, 2, 0x00000001))
        self.assertEqual((d["w"], d["h"]), (2, 2))
        self.assertEqual(len(d["walls"]), 1)
        self.assertIsNotNone(d["subst"])
        self.assertEqual(mapview.ds1_layer_hash(d), V2_GOLDEN_LAYERHASH)

    def test_layerhash_interleaves_wall_and_orient(self):
        # two wall layers: hash must interleave (wall, orient) pairs like the
        # C build/ds1_test FILE mode, not concatenate walls then orients.
        def grid(v):
            return [v] * 4

        d = {"walls": [grid(0x01), grid(0x03)],
             "orients": [grid(0x02), grid(0x04)],
             "floors": [grid(0x05)], "shadow": None, "subst": None}
        h = 2166136261
        # stream order is whole (wall, orient) grid pairs, like the C FILE
        # mode: wall0, orient0, wall1, orient1, then floors
        for v in [0x01] * 4 + [0x02] * 4 + [0x03] * 4 + [0x04] * 4 + [0x05] * 4:
            for shift in (0, 8, 16, 24):
                h ^= (v >> shift) & 0xFF
                h = (h * 16777619) & 0xFFFFFFFF
        self.assertEqual(mapview.ds1_layer_hash(d), h & 0xFFFFFFFF)

    def test_v18_ds1_parses_objects_and_npcs(self):
        d = mapview.ds1_parse(ds1_v18(nobjects=3, nnpcs=2, npaths=2))
        self.assertEqual(d["version"], 18)
        self.assertEqual(len(d["objects"]), 3)
        self.assertEqual(len(d["npcs"]), 2)
        self.assertEqual([len(n["paths"]) for n in d["npcs"]], [2, 2])
        self.assertEqual(d["npcs"][0]["paths"][0]["action"], 0)


class ErrorContractTests(MapviewTestBase):
    """In-process: every bad input raises SystemExit with a message string."""

    def test_missing_file(self):
        self.assert_input_error(
            ["ds1", str(self.dir / "nope.ds1")], "No such file")

    def test_directory_as_input(self):
        self.assert_input_error(["dt1", str(self.dir)], "Is a directory")

    def test_truncated_dt1_header(self):
        path = write(self.dir / "cut.dt1", dt1_rle_tile()[0][:10])
        self.assert_input_error(["dt1", str(path)], "truncated header")

    def test_truncated_dt1_body(self):
        path = write(self.dir / "cut.dt1", dt1_rle_tile()[0][:300])
        self.assert_input_error(["dt1", str(path)], "body out of range")

    def test_truncated_dt1_block_data(self):
        blob = bytearray(dt1_rle_tile()[0])
        path = write(self.dir / "cut.dt1", bytes(blob[:-50]))
        self.assert_input_error(["dt1", str(path)], "block data out of range")

    def test_truncated_ds1_layer_stream(self):
        path = write(self.dir / "cut.ds1", ds1_v2()[:40])
        self.assert_input_error(["ds1", str(path)], "truncated layer stream")

    def test_truncated_ds1_object_table(self):
        # objects start at byte 108 (16 hdr + 4 subst + 4 nfiles + 8 name
        # + 8 counts + 64 streams + 4 nobj); cut inside the first object
        path = write(self.dir / "cut.ds1", ds1_v18()[:115])
        self.assert_input_error(["ds1", str(path)], "object table truncated")

    def test_truncated_ds1_npc_path(self):
        blob = ds1_v18()
        path = write(self.dir / "cut.ds1", blob[:-3])
        self.assert_input_error(["ds1", str(path)], "npc path truncated")

    def test_unterminated_ds1_filename(self):
        out = struct.pack("<iiii", 18, 1, 1, 0) + struct.pack("<i", 0)
        out += struct.pack("<i", 1) + b"unterminated"  # no NUL
        path = write(self.dir / "cut.ds1", out)
        self.assert_input_error(["ds1", str(path)], "file name not terminated")

    def test_tile_index_out_of_range(self):
        path = write(self.dir / "t.dt1", dt1_rle_tile()[0])
        self.assert_input_error(["dt1", str(path), "--tile", "1"],
                                "out of range")


class CliTests(MapviewTestBase):
    """Subprocess level: real exit codes and stderr bytes."""

    def test_success_ds1_exit0(self):
        path = write(self.dir / "ok.ds1", ds1_v2())
        proc = self.run_cli("ds1", str(path))
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("version 2, 2x2", proc.stdout)
        self.assertIn(f"layerhash={V2_GOLDEN_LAYERHASH:08x}", proc.stdout)
        self.assertNotIn("Traceback", proc.stderr)

    def test_missing_file_exit1_no_traceback(self):
        proc = self.run_cli("ds1", str(self.dir / "missing.ds1"))
        self.assertEqual(proc.returncode, 1)
        self.assertIn("No such file", proc.stderr)
        self.assertNotIn("Traceback", proc.stderr)

    def test_truncated_input_exit1(self):
        path = write(self.dir / "t.dt1", dt1_rle_tile()[0][:10])
        proc = self.run_cli("dt1", str(path))
        self.assertEqual(proc.returncode, 1)
        self.assertIn("truncated header", proc.stderr)
        self.assertNotIn("Traceback", proc.stderr)

    def test_output_requires_palette_exit2(self):
        path = write(self.dir / "t.dt1", dt1_rle_tile()[0])
        proc = self.run_cli("dt1", str(path), "-o", str(self.dir / "x.png"))
        self.assertEqual(proc.returncode, 2)
        self.assertIn("-o requires --pal", proc.stderr)

    def test_scale_zero_exit2(self):
        path = write(self.dir / "ok.ds1", ds1_v2())
        pal = write(self.dir / "p.dat", bytes(range(256)) * 3)
        proc = self.run_cli("render", str(path), "--tiles", "x.dt1",
                            "--pal", str(pal), "--scale", "0",
                            "-o", str(self.dir / "x.png"))
        self.assertEqual(proc.returncode, 2)
        self.assertIn("must be >= 1", proc.stderr)

    def test_dt1_writes_png(self):
        blob, _ = dt1_rle_tile()
        path = write(self.dir / "t.dt1", blob)
        pal = write(self.dir / "p.dat", bytes(range(256)) * 3)
        out = self.dir / "tile0.png"
        code, _, stdout = self.run_main(
            ["dt1", str(path), "--pal", str(pal), "-o", str(out)])
        self.assertIsNone(code, stdout)
        self.assertTrue(out.exists())
        self.assertEqual(self.png_dims(out), (32, 32))

    def test_render_composes_floor_png(self):
        ds1 = write(self.dir / "r.ds1", ds1_v2(2, 2, 0x00000001))
        dt1 = write(self.dir / "floor.dt1", dt1_rle_tile()[0])
        pal = write(self.dir / "p.dat", bytes(range(256)) * 3)
        out = self.dir / "preview.png"
        code, err, stdout = self.run_main(
            ["render", str(ds1), "--tiles", str(dt1), "--pal", str(pal),
             "-o", str(out)])
        self.assertIsNone(code, err + stdout)
        self.assertEqual(self.png_dims(out), ((2 + 2) * 80, (2 + 2) * 40 + 8))

    def test_render_scale2_and_determinism(self):
        ds1 = write(self.dir / "r.ds1", ds1_v2(2, 2, 0x00000001))
        dt1 = write(self.dir / "floor.dt1", dt1_rle_tile()[0])
        pal = write(self.dir / "p.dat", bytes(range(256)) * 3)
        outs = [self.dir / f"s{i}.png" for i in range(3)]
        for i, out in enumerate(outs[:2]):
            code, err, _ = self.run_main(
                ["render", str(ds1), "--tiles", str(dt1), "--pal", str(pal),
                 "--scale", "2", "-o", str(out)])
            self.assertIsNone(code, err)
        self.assertEqual(self.png_dims(outs[0]), (320 * 2, 168 * 2))
        code, err, _ = self.run_main(
            ["render", str(ds1), "--tiles", str(dt1), "--pal", str(pal),
             "--scale", "2", "-o", str(outs[2])])
        self.assertIsNone(code, err)
        self.assertEqual(hashlib.sha256(outs[0].read_bytes()).digest(),
                         hashlib.sha256(outs[2].read_bytes()).digest())

    def test_short_palette_rejected(self):
        path = write(self.dir / "t.dt1", dt1_rle_tile()[0])
        pal = write(self.dir / "short.dat", b"\0" * 100)
        self.assert_input_error(
            ["dt1", str(path), "--pal", str(pal)], "not a pal.dat")

    def test_short_pl2_rejected(self):
        ds1 = write(self.dir / "r.ds1", ds1_v2())
        dt1 = write(self.dir / "floor.dt1", dt1_rle_tile()[0])
        pal = write(self.dir / "p.dat", bytes(range(256)) * 3)
        pl2 = write(self.dir / "short.pl2", b"\0" * 1000)
        self.assert_input_error(
            ["render", str(ds1), "--tiles", str(dt1), "--pal", str(pal),
             "--pl2", str(pl2), "-o", str(self.dir / "x.png")], "not a Pal.pl2")


if __name__ == "__main__":
    unittest.main(verbosity=2)
