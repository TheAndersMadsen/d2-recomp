#!/usr/bin/env python3
"""Tests for tools/realm/snapshot.py (realm slice 1: the 0x53 codec).

Pure stdlib unittest on SYNTHETIC fixtures, mirroring tests/glm_wave2/ style.
The 0x53 layout is FULLY byte-pinned by BUNDLES §1.7.4, so every pinned
offset gets an explicit byte assertion, plus round-trips, range checks, and
strict-decoder rejections. The record's 16th byte (+15) is the one UNNAMED
field (ADOPTION §9 Q1): encoded as a reserved zero with a TODO offset, its
test SKIPPED per the unpinned-field rule.

Run:  python3 tests/realm/snapshot_test.py
"""
from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import snapshot as snap  # noqa: E402
from realm.snapshot import (  # noqa: E402
    UnitState,
    SnapshotError,
    decode_snapshot,
    encode_snapshot,
    quantize_hp,
    subtiles_to_fixed,
)


def sample_unit(unit_id: int = 0x01020304) -> UnitState:
    return UnitState.of(unit_id, x=subtiles_to_fixed(107), y=subtiles_to_fixed(84),
                        direction=31, mode="WL", frame=12, anim_rate=40,
                        hp=quantize_hp(77, 128), flags=0x01)


class WireLayoutTests(unittest.TestCase):
    """Every byte the spec pins gets an explicit offset assertion."""

    def setUp(self):
        self.unit = sample_unit()
        self.wire = encode_snapshot(0x01020304, [self.unit])

    def test_total_length_is_7_plus_16n(self):
        self.assertEqual(len(self.wire), 7 + 16)

    def test_pinned_offsets(self):
        w = self.wire
        self.assertEqual(w[0], 0x53)                      # +0 magic
        self.assertEqual(struct.unpack_from("<I", w, 1)[0],
                         0x01020304)                      # +1 tick u32 LE
        self.assertEqual(struct.unpack_from("<H", w, 5)[0], 1)  # +5 unitCount
        rec = w[7:23]
        self.assertEqual(struct.unpack_from("<I", rec, 0)[0],
                         self.unit.id)                    # +0 id u32
        self.assertEqual(struct.unpack_from("<H", rec, 4)[0],
                         107 << 4)                        # +4 x /16 fixed
        self.assertEqual(struct.unpack_from("<H", rec, 6)[0],
                         84 << 4)                         # +6 y /16 fixed
        self.assertEqual(rec[8], 31)                      # +8 direction
        self.assertEqual(rec[9], snap.MODE_INDEX["WL"])   # +9 mode index
        self.assertEqual(struct.unpack_from("<H", rec, 10)[0], 12)  # +10 frame
        self.assertEqual(rec[12], 40 << 2)                # +12 animRate << 2
        self.assertEqual(rec[13], quantize_hp(77, 128))   # +13 hp fraction
        self.assertEqual(rec[14], 0x01)                   # +14 flags

    def test_multi_unit_count_and_length(self):
        units = [sample_unit(i) for i in range(5)]
        wire = encode_snapshot(7, units)
        self.assertEqual(len(wire), 7 + 16 * 5)
        self.assertEqual(struct.unpack_from("<H", wire, 5)[0], 5)
        tick, back = decode_snapshot(wire)
        self.assertEqual(tick, 7)
        self.assertEqual(back, units)

    def test_mode_enum_is_the_pinned_23_names(self):
        # BUNDLES §1.7.4: NU WL RN GH TN TW A1 A2 BL SC TH KK S1..S4 DT DD
        # SQ KB OP ON S5 — index order is the wire value.
        self.assertEqual(
            snap.MODE_NAMES,
            ("NU", "WL", "RN", "GH", "TN", "TW", "A1", "A2", "BL", "SC", "TH",
             "KK", "S1", "S2", "S3", "S4", "DT", "DD", "SQ", "KB", "OP", "ON",
             "S5"))
        self.assertEqual(snap.MODE_INDEX["NU"], 0)
        self.assertEqual(snap.MODE_INDEX["DT"], 16)
        self.assertEqual(snap.MODE_INDEX["S5"], 22)

    def test_every_mode_round_trips(self):
        for idx, name in enumerate(snap.MODE_NAMES):
            unit = UnitState.of(1, 0, 0, 0, name, 0, anim_rate=1, hp=1, flags=0)
            _, back = decode_snapshot(encode_snapshot(0, [unit]))
            self.assertEqual(back[0].mode, idx)
            self.assertEqual(back[0].mode_name(), name)

    @unittest.skip("TODO(offset) wire +15: the record's 16th byte is UNNAMED in "
                   "the spec (fields sum to 15) — ADOPTION §9 Q1; we encode "
                   "reserved=0 until confirmed, and never claim it as coverage")
    def test_reserved_byte_15_todo_unpinned(self):
        wire = encode_snapshot(1, [sample_unit()])
        self.assertEqual(wire[7 + 15], 0)


class RoundTripTests(unittest.TestCase):
    def test_full_round_trip_preserves_all_fields(self):
        unit = sample_unit()
        _, back = decode_snapshot(encode_snapshot(0xCAFE, [unit]))
        self.assertEqual(back, [unit])

    def test_empty_roster(self):
        tick, units = decode_snapshot(encode_snapshot(99, []))
        self.assertEqual((tick, units), (99, []))

    def test_typical_screen_size_in_spec_band(self):
        # §1.7.4: ~200-600 B/tick for a typical screen.
        wire = encode_snapshot(1, [sample_unit(i) for i in range(20)])
        self.assertTrue(200 <= len(wire) <= 600, len(wire))


class ValidationTests(unittest.TestCase):
    def test_direction_above_63_rejected(self):
        bad = UnitState(1, 0, 0, 64, 0, 0, 4, 0, 0)
        with self.assertRaises(SnapshotError):
            encode_snapshot(0, [bad])

    def test_mode_outside_enum_rejected(self):
        bad = UnitState(1, 0, 0, 0, len(snap.MODE_NAMES), 0, 4, 0, 0)
        with self.assertRaises(SnapshotError):
            encode_snapshot(0, [bad])

    def test_anim_rate_over_63_rejected(self):
        with self.assertRaises(SnapshotError):
            UnitState.of(1, 0, 0, 0, "NU", 0, anim_rate=64, hp=0, flags=0)

    def test_hp_out_of_range_rejected(self):
        with self.assertRaises(SnapshotError):
            encode_snapshot(0, [UnitState(1, 0, 0, 0, 0, 0, 4, 256, 0)])

    def test_u16_coordinate_overflow_rejected(self):
        with self.assertRaises(SnapshotError):
            subtiles_to_fixed(0x10000)

    def test_quantize_hp_bounds(self):
        self.assertEqual(quantize_hp(0, 128), 0)
        self.assertEqual(quantize_hp(128, 128), 255)
        self.assertEqual(quantize_hp(-5, 128), 0)   # clamped
        self.assertEqual(quantize_hp(999, 128), 255)  # clamped
        with self.assertRaises(SnapshotError):
            quantize_hp(10, 0)


class StrictDecoderTests(unittest.TestCase):
    def test_bad_magic_rejected(self):
        with self.assertRaises(SnapshotError):
            decode_snapshot(b"\x54" + b"\x00" * 6)

    def test_truncated_header_rejected(self):
        with self.assertRaises(SnapshotError):
            decode_snapshot(b"\x53\x01\x02")

    def test_declared_count_vs_actual_size_mismatch_rejected(self):
        wire = encode_snapshot(1, [sample_unit()])
        with self.assertRaises(SnapshotError):
            decode_snapshot(wire[:-1])   # short
        with self.assertRaises(SnapshotError):
            decode_snapshot(wire + b"\x00" * 16)  # long

    def test_trailing_garbage_unit_count_inflation_rejected(self):
        wire = bytearray(encode_snapshot(1, [sample_unit()]))
        struct.pack_into("<H", wire, 5, 2)  # claim 2 units, deliver 1
        with self.assertRaises(SnapshotError):
            decode_snapshot(bytes(wire))


if __name__ == "__main__":
    unittest.main(verbosity=2)
