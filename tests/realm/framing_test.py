#!/usr/bin/env python3
"""Tests for tools/realm/framing.py (realm slice 1: the frame carrier).

Pure stdlib unittest on SYNTHETIC fixtures, mirroring tests/glm_wave2/ style:

  * text/binary frame encode+decode round-trips,
  * incremental delivery (byte-at-a-time, arbitrary splits, coalesced),
  * malformed-stream handling (unknown kind, oversized length, truncated
    tail at EOF),
  * JSON envelope helpers ({t: opcode} text frames, BUNDLES §1.7.1),
  * the no-checksum property: frames carry no MAC/CRC field (BUNDLES §1.7).

The carrier HEADER LAYOUT test is SKIPPED on purpose: d2o inherits framing
from WebSocket, so kind@+0 / u32-LE-length@+1 are OUR shim (TODO, ADOPTION
§9 Q13) — pinned in code, not by the protocol spec, and never asserted as
spec coverage.

Run:  python3 tests/realm/framing_test.py
"""
from __future__ import annotations

import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from realm import framing  # noqa: E402
from realm.framing import (  # noqa: E402
    FRAME_KIND_BINARY,
    FRAME_KIND_TEXT,
    Frame,
    FramingError,
    StreamFramer,
)


def text_frame(envelope: dict) -> bytes:
    return framing.encode_frame(FRAME_KIND_TEXT,
                                json.dumps(envelope).encode("utf-8"))


class RoundTripTests(unittest.TestCase):
    def test_text_frame_round_trip(self):
        envelope = {"t": "hello", "version": 1, "dataHash": "0123abcd"}
        wire = framing.encode(Frame.text(json.dumps(envelope)))
        (back,) = StreamFramer().feed(wire)
        self.assertEqual(back.kind, FRAME_KIND_TEXT)
        self.assertEqual(back.json(), envelope)

    def test_binary_frame_round_trip(self):
        blob = bytes([0x53, 1, 0, 0, 0, 0, 0])  # snapshot-shaped, len 7
        (back,) = StreamFramer().feed(framing.encode(Frame.binary(blob)))
        self.assertEqual(back.kind, FRAME_KIND_BINARY)
        self.assertEqual(back.payload, blob)

    def test_json_helper_round_trip(self):
        envelope = {"t": "ping", "n": 1234.5}
        (back,) = StreamFramer().feed(framing.encode(Frame.from_json(envelope)))
        self.assertEqual(back.json(), envelope)

    def test_adjacent_frames_in_one_feed(self):
        wire = (framing.encode(Frame.from_json({"t": "ping", "n": 1}))
                + framing.encode(Frame.binary(b"\x53" + b"\x00" * 6))
                + framing.encode(Frame.from_json({"t": "pong", "n": 1})))
        frames = StreamFramer().feed(wire)
        self.assertEqual([f.kind for f in frames],
                         [FRAME_KIND_TEXT, FRAME_KIND_BINARY, FRAME_KIND_TEXT])
        self.assertEqual([f.json()["t"] if f.kind == FRAME_KIND_TEXT else None
                          for f in frames], ["ping", None, "pong"])

    def test_byte_at_a_time_delivery(self):
        wire = text_frame({"t": "welcome"})
        framer = StreamFramer()
        out: list = []
        for i in range(len(wire)):
            out += framer.feed(wire[i:i + 1])
        self.assertEqual(len(out), 1)
        self.assertEqual(out[0].json(), {"t": "welcome"})

    def test_every_split_point(self):
        wire = (framing.encode(Frame.from_json({"t": "a"}))
                + framing.encode(Frame.binary(b"ABCD")))
        expected = [Frame(FRAME_KIND_TEXT, b'{"t":"a"}'),
                    Frame(FRAME_KIND_BINARY, b"ABCD")]
        for cut in range(1, len(wire)):
            framer = StreamFramer()
            self.assertEqual(framer.feed(wire[:cut]) + framer.feed(wire[cut:]),
                             expected, f"split at {cut}")

    def test_empty_binary_frame_round_trip(self):
        (back,) = StreamFramer().feed(framing.encode(Frame.binary(b"")))
        self.assertEqual(back.payload, b"")


class MalformedStreamTests(unittest.TestCase):
    def test_unknown_kind_rejected_at_header(self):
        bad = bytes([0x7F]) + struct.pack("<I", 0)
        with self.assertRaises(FramingError):
            StreamFramer().feed(bad)

    def test_oversized_declared_length_rejected(self):
        bad = bytes([FRAME_KIND_TEXT]) + struct.pack("<I", framing.MAX_FRAME_BYTES + 1)
        with self.assertRaises(FramingError):
            StreamFramer().feed(bad)

    def test_truncated_tail_raises_at_eof(self):
        framer = StreamFramer()
        self.assertEqual(framer.feed(text_frame({"t": "ready"})[:-3]), [])
        with self.assertRaises(FramingError):
            framer.feed_eof()

    def test_oversized_actual_frame_rejected_on_encode(self):
        with self.assertRaises(FramingError):
            framing.encode_frame(FRAME_KIND_TEXT, b"x" * (framing.MAX_FRAME_BYTES + 1))

    def test_json_on_binary_frame_rejected(self):
        with self.assertRaises(FramingError):
            Frame.binary(b"\x53").json()

    def test_non_object_text_frame_rejected(self):
        frame = Frame.text(b"[1,2,3]")
        with self.assertRaises(FramingError):
            frame.json()


class SpecPropertyTests(unittest.TestCase):
    def test_no_checksum_field_exists(self):
        # BUNDLES §1.7: "TLS is the only crypto layer (no message MACs)" —
        # the carrier must add no checksum/MAC field of its own.
        wire = framing.encode(Frame.binary(b"payload"))
        self.assertEqual(len(wire), 5 + len(b"payload"))

    def test_frame_kinds_match_the_two_spec_planes(self):
        # Exactly two planes: JSON control text, binary world state.
        self.assertEqual({FRAME_KIND_TEXT, FRAME_KIND_BINARY}, {0x01, 0x02})

    @unittest.skip("TODO(offsets): carrier header (kind @+0, u32 LE len @+1..4) "
                   "is OUR WebSocket shim — ADOPTION §9 Q13; d2o spec pins frame "
                   "content only, so this is not spec-pinned coverage")
    def test_header_layout_todo_unpinned(self):
        # Encoded anyway so the layout is explicit, but skipped per the
        # TODO-with-offset rule: nothing here is claimed from the spec.
        self.assertEqual(framing.encode_frame(FRAME_KIND_TEXT, b""),
                         b"\x01\x00\x00\x00\x00")
        self.assertEqual(framing.encode_frame(FRAME_KIND_BINARY, b"AB"),
                         b"\x02\x02\x00\x00\x00AB")


if __name__ == "__main__":
    unittest.main(verbosity=2)
