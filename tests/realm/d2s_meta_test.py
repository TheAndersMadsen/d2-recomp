#!/usr/bin/env python3
"""Tests for tools/realm/d2s_meta.py (realm slice 2: blob-derived chars).

The .d2s format facts under test are the ones this tree pins —
runtime/include/d2r/d2s.h, docs/research/formats.md §8, and the offsets
tools/fleet/run_postmortem.py verified against the oracle runtime/src/d2s.c
and real fleet saves. Every blob here is SYNTHETIC (d2s_meta.synthetic_save,
built from those documented facts in-test) — no Blizzard bytes, per
docs/LEGAL.md and the repo guard (.d2s is a blocked extension).

Run:  python3 tests/realm/d2s_meta_test.py
"""
from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import d2s_meta  # noqa: E402
from realm.d2s_meta import (D2S_HEADER_SIZE, D2S_MAGIC, D2sMetaError,  # noqa: E402
                            OFF_CHECKSUM, OFF_CLASS, OFF_LEVEL, OFF_NAME,
                            OFF_SAVED, OFF_SIZE, OFF_STATUS, OFF_VERSION,
                            STATUS_DIED, STATUS_EXPANSION, STATUS_HARDCORE,
                            checksum, parse_meta, synthetic_save)


class LayoutConstantsTests(unittest.TestCase):
    """The offsets are cross-checked against three in-tree sources."""

    def test_offsets_match_the_pinned_header(self):
        self.assertEqual(D2S_MAGIC, 0xAA55AA55)
        self.assertEqual(OFF_VERSION, 0x04)
        self.assertEqual(OFF_SIZE, 0x08)
        self.assertEqual(OFF_CHECKSUM, 0x0C)
        self.assertEqual(OFF_NAME, 0x14)
        self.assertEqual(OFF_STATUS, 0x24)
        self.assertEqual(OFF_CLASS, 0x28)
        self.assertEqual(OFF_LEVEL, 0x2B)
        self.assertEqual(OFF_SAVED, 0x34)
        self.assertEqual(D2S_HEADER_SIZE, 765)

    def test_status_bits_match_d2s_h(self):
        # d2s.h:147 — "bit2 hardcore, bit3 died, bit5 expansion".
        self.assertEqual(STATUS_HARDCORE, 0x04)
        self.assertEqual(STATUS_DIED, 0x08)
        self.assertEqual(STATUS_EXPANSION, 0x20)

    def test_class_table(self):
        self.assertEqual(d2s_meta.CLASSES,
                         ("Amazon", "Sorceress", "Necromancer", "Paladin",
                          "Barbarian", "Druid", "Assassin"))
        self.assertEqual(d2s_meta.CLASS_CODES,
                         ("ama", "sor", "nec", "pal", "bar", "dru", "ass"))
        self.assertEqual(d2s_meta.class_name(3), "Paladin")
        self.assertEqual(d2s_meta.class_code(3), "pal")
        with self.assertRaises(D2sMetaError):
            d2s_meta.class_name(7)
        with self.assertRaises(D2sMetaError):
            d2s_meta.class_code(-1)


class ChecksumTests(unittest.TestCase):
    def test_checksum_is_the_rotate_left_sum(self):
        # d2r_d2s_checksum: sum = rotl32(sum,1) + byte, checksum bytes zero.
        blob = synthetic_save("CkSum", 4)
        hand = 0
        for i, b in enumerate(blob):
            if OFF_CHECKSUM <= i < OFF_CHECKSUM + 4:
                b = 0
            hand = ((hand << 1) | (hand >> 31)) + b
            hand &= 0xFFFFFFFF
        self.assertEqual(checksum(blob), hand)
        # Changing any non-checksum byte changes the sum.
        corrupt = bytearray(blob)
        corrupt[OFF_NAME] ^= 0x01
        self.assertNotEqual(checksum(bytes(corrupt)), checksum(blob))


class ParseMetaTests(unittest.TestCase):
    def test_round_trip_of_a_synthetic_blob(self):
        blob = synthetic_save("FleetHero", 4, level=7, hardcore=False,
                              expansion=True, created=1700000000,
                              saved=1700000123)
        meta = parse_meta(blob)
        self.assertEqual(meta.name, "FleetHero")
        self.assertEqual(meta.cls, 4)
        self.assertEqual(meta.class_name, "Barbarian")
        self.assertEqual(meta.class_code, "bar")
        self.assertEqual(meta.level, 7)
        self.assertFalse(meta.hardcore)
        self.assertFalse(meta.died)
        self.assertTrue(meta.expansion)
        self.assertEqual(meta.version, 96)
        self.assertEqual(meta.created, 1700000000)
        self.assertEqual(meta.saved, 1700000123)
        self.assertEqual(meta.size_bytes, D2S_HEADER_SIZE)
        self.assertTrue(meta.checksum_ok)

    def test_all_seven_classes_round_trip(self):
        for cls_id, code in enumerate(d2s_meta.CLASS_CODES):
            with self.subTest(cls=cls_id):
                meta = parse_meta(synthetic_save("Heroine", cls_id))
                self.assertEqual(meta.class_code, code)

    def test_status_flags_derive_from_the_blob(self):
        hc = synthetic_save("Hardcore", 0, hardcore=True, expansion=False)
        meta = parse_meta(hc)
        self.assertTrue(meta.hardcore and not meta.expansion
                        and not meta.died)
        # `died` is a game-set flag, never a creation flag: flip it into an
        # existing blob (as the game would) and fix the checksum up — the
        # parser then derives it like any other status bit.
        dead_ba = bytearray(synthetic_save("Died", 0))
        dead_ba[OFF_STATUS] |= STATUS_DIED
        struct.pack_into("<I", dead_ba, OFF_CHECKSUM, checksum(bytes(dead_ba)))
        meta = parse_meta(bytes(dead_ba))
        self.assertTrue(meta.died)

    def test_name_is_nul_padded_ascii_16b(self):
        blob = synthetic_save("Short", 0)
        raw_name = blob[OFF_NAME:OFF_NAME + 16]
        self.assertEqual(raw_name, b"Short" + b"\x00" * 11)
        self.assertEqual(parse_meta(blob).name, "Short")

    def test_max_length_name(self):
        meta = parse_meta(synthetic_save("123456789012345", 6))  # 15 chars
        self.assertEqual(meta.name, "123456789012345")

    def test_name_field_legs_refused_at_intake(self):
        # REVIEW_SLICE2-3 finding 1 (proven fix): parse_meta is the realm's
        # blob-intake gate, so the NAME is part of the verify shape — an
        # empty field, a 16-byte unterminated name (d2s.h D2R_D2S_MAX_NAME
        # is 15), or an 8-bit byte is refused, not silently normalized
        # (a U+FFFD replacement would let distinct blobs collide on one
        # derived name). Each probe blob is otherwise well-formed: magic,
        # version, size, and a fixed-up checksum, so ONLY the name leg
        # can fire.
        def patched_name_blob(name_bytes: bytes) -> bytes:
            blob = bytearray(synthetic_save("base", 0))
            blob[OFF_NAME:OFF_NAME + 16] = name_bytes.ljust(16, b"\x00")
            struct.pack_into("<I", blob, OFF_CHECKSUM, checksum(bytes(blob)))
            return bytes(blob)

        with self.assertRaises(D2sMetaError):
            parse_meta(patched_name_blob(b""))            # all-NUL field
        with self.assertRaises(D2sMetaError):
            parse_meta(patched_name_blob(b"sixteencharsname"))  # 16, no NUL
        with self.assertRaises(D2sMetaError):
            parse_meta(patched_name_blob(b"ab\xff"))      # 8-bit byte
        # ...and a legal 15-char name still parses (the cap is inclusive).
        meta = parse_meta(patched_name_blob(b"123456789012345"))
        self.assertEqual(meta.name, "123456789012345")

    def test_mangled_name_never_reaches_char_record(self):
        # The realm's only blob gate is CharRecord.__post_init__ -> parse_meta:
        # a checksum-valid blob with a hostile name field is refused at
        # construction, so no nameless/mangled element can reach the wire.
        from realm.loopback import CharRecord
        blob = bytearray(synthetic_save("base", 0))
        blob[OFF_NAME:OFF_NAME + 16] = b"\x00" * 16
        struct.pack_into("<I", blob, OFF_CHECKSUM, checksum(bytes(blob)))
        with self.assertRaises(D2sMetaError):
            CharRecord(blob=bytes(blob))

    def test_refusals_mirror_d2r_d2s_verify(self):
        good = synthetic_save("Good", 0)
        # truncated header
        with self.assertRaises(D2sMetaError):
            parse_meta(good[:D2S_HEADER_SIZE - 1])
        # bad magic
        bad = bytearray(good)
        struct.pack_into("<I", bad, 0, 0xDEADBEEF)
        with self.assertRaises(D2sMetaError):
            parse_meta(bytes(bad))
        # wrong version
        bad = bytearray(good)
        struct.pack_into("<I", bad, OFF_VERSION, 89)  # 1.08-era: GAP-1
        with self.assertRaises(D2sMetaError):
            parse_meta(bytes(bad))
        # size field lies
        bad = bytearray(good)
        struct.pack_into("<I", bad, OFF_SIZE, D2S_HEADER_SIZE + 1)
        with self.assertRaises(D2sMetaError):
            parse_meta(bytes(bad))
        # checksum corrupted
        bad = bytearray(good)
        bad[OFF_LEVEL] ^= 0xFF
        with self.assertRaises(D2sMetaError):
            parse_meta(bytes(bad))
        # ...but the strict check can be bypassed explicitly (inspection)
        meta = parse_meta(bytes(bad), verify_checksum=False)
        self.assertFalse(meta.checksum_ok)

    def test_builder_rejects_bad_names_and_levels(self):
        with self.assertRaises(D2sMetaError):
            synthetic_save("", 0)
        with self.assertRaises(D2sMetaError):
            synthetic_save("1234567890123456", 0)  # 16 chars > NAME_LEN
        with self.assertRaises(D2sMetaError):
            synthetic_save("Ok", 9)  # class out of range
        with self.assertRaises(D2sMetaError):
            synthetic_save("Ok", 0, level=256)


class EnvelopeTests(unittest.TestCase):
    def test_element_is_the_adoption_shape(self):
        # ADOPTION §6: name/class/level + hardcore/expansion from the blob;
        # ladder is the realm-side creation intent (no pinned .d2s bit).
        blob = synthetic_save("Selene", 1, hardcore=False, expansion=True)
        element = parse_meta(blob).envelope(ladder=True)
        self.assertEqual(element, {"name": "Selene", "cls": "sor",
                                   "level": 1, "hardcore": False,
                                   "expansion": True, "ladder": True})

    def test_element_matches_the_messages_registry_sample(self):
        # One source of truth: the registry's pinned char element shape.
        from realm.messages import CHAR_ELEMENT_FIELDS
        element = parse_meta(synthetic_save("Chara", 3)).envelope()
        self.assertEqual(set(element), set(CHAR_ELEMENT_FIELDS))


if __name__ == "__main__":
    unittest.main(verbosity=2)
