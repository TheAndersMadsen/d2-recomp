#!/usr/bin/env python3
"""framing.py — length-prefixed text/binary frame carrier (realm slice 1).

WHAT THE SPEC PINS (BUNDLES §1.7): the realm protocol rides WebSocket; the
control plane is JSON TEXT frames ({t: opcode, ...} envelopes, §1.7.1–§1.7.3)
and world state is BINARY frames (the 0x53 snapshot, §1.7.4). TLS is the only
crypto layer — there are NO message MACs and NO per-frame checksums anywhere
in the spec.

WHAT THE SPEC DOES NOT PIN — our transport shim, TODO(offsets), ADOPTION §9
Q13 (endpoint/containment choice still open): d2o inherits its framing from
RFC 6455 WebSocket, so no byte-level carrier header is documented. Our
loopback harness needs a deterministic in-process carrier, so we use the
minimal equivalent of WS's text/binary frame dichotomy:

    offset size  field
    0      1     kind:  0x01 = text (JSON control), 0x02 = binary (snapshot)
    1      4     payload length, u32 LE
    5      N     payload

Both header fields are TODO(offsets) above — replace this carrier wholesale
with real WebSocket framing when a network endpoint is chartered; nothing
else in this package reads it.

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import json
import struct
from dataclasses import dataclass

FRAME_KIND_TEXT = 0x01  # JSON control frame ({t: ...} envelope), BUNDLES §1.7.1
FRAME_KIND_BINARY = 0x02  # binary world-state frame (0x53 snapshot), §1.7.4

HEADER_SIZE = 5  # TODO(offsets): kind @ +0, u32 LE length @ +1..+4 — our shim
LENGTH_OFFSET = 1  # TODO(offsets)
KIND_OFFSET = 0  # TODO(offsets)

# Our carrier guard, not a spec constant (WebSocket has its own limits).
# Snapshots run ~200-600 B/tick (§1.7.4), so 1 MiB leaves huge headroom.
MAX_FRAME_BYTES = 1 << 20


class FramingError(ValueError):
    """Malformed carrier stream: bad kind, oversized frame, truncated tail."""


@dataclass(frozen=True)
class Frame:
    """One carrier frame: control-plane text or binary world state."""

    kind: int
    payload: bytes

    @staticmethod
    def text(payload: bytes | str) -> "Frame":
        raw = payload.encode("utf-8") if isinstance(payload, str) else bytes(payload)
        return Frame(FRAME_KIND_TEXT, raw)

    @staticmethod
    def binary(payload: bytes) -> "Frame":
        return Frame(FRAME_KIND_BINARY, bytes(payload))

    def json(self) -> dict:
        """Decode a text frame's JSON envelope (the {t: opcode, ...} form)."""
        if self.kind != FRAME_KIND_TEXT:
            raise FramingError(f"json() on binary frame (kind=0x{self.kind:02x})")
        value = json.loads(self.payload.decode("utf-8"))
        if not isinstance(value, dict):
            raise FramingError("control frame is not a JSON object")
        return value

    @staticmethod
    def from_json(envelope: dict) -> "Frame":
        return Frame.text(json.dumps(envelope, separators=(",", ":")))


def encode_frame(kind: int, payload: bytes) -> bytes:
    """Encode one frame: kind byte + u32 LE length + payload (TODO header)."""
    if kind not in (FRAME_KIND_TEXT, FRAME_KIND_BINARY):
        raise FramingError(f"unknown frame kind 0x{kind:02x}")
    raw = bytes(payload)
    if len(raw) > MAX_FRAME_BYTES:
        raise FramingError(f"frame too large: {len(raw)} > {MAX_FRAME_BYTES}")
    return bytes([kind]) + struct.pack("<I", len(raw)) + raw


def encode(frame: Frame) -> bytes:
    return encode_frame(frame.kind, frame.payload)


def decode_header(head: bytes) -> tuple[int, int]:
    """Parse (kind, payload_length) from a HEADER_SIZE-byte prefix."""
    if len(head) < HEADER_SIZE:
        raise FramingError(f"short header: {len(head)} < {HEADER_SIZE}")
    kind = head[KIND_OFFSET]
    if kind not in (FRAME_KIND_TEXT, FRAME_KIND_BINARY):
        raise FramingError(f"unknown frame kind 0x{kind:02x} at +{KIND_OFFSET}")
    (length,) = struct.unpack_from("<I", head, LENGTH_OFFSET)
    if length > MAX_FRAME_BYTES:
        raise FramingError(f"declared length {length} > {MAX_FRAME_BYTES}")
    return kind, length


class StreamFramer:
    """Incremental decoder: feed carrier bytes, get whole Frames out."""

    def __init__(self) -> None:
        self._buf = bytearray()

    def feed(self, data: bytes) -> list[Frame]:
        self._buf += data
        frames = []
        while len(self._buf) >= HEADER_SIZE:
            kind, length = decode_header(self._buf[:HEADER_SIZE])
            end = HEADER_SIZE + length
            if len(self._buf) < end:
                break
            frames.append(Frame(kind, bytes(self._buf[HEADER_SIZE:end])))
            del self._buf[:end]
        return frames

    def feed_eof(self) -> list[Frame]:
        """Flush at end-of-stream; a non-empty remainder is a protocol error."""
        if self._buf:
            raise FramingError(f"truncated frame tail: {len(self._buf)} bytes")
        return []

    def pending_bytes(self) -> int:
        """Bytes buffered but not yet a whole frame. The adapter tap
        (adapter_tap.py) probes this at end-of-stream: a non-zero count
        is a truncated carrier tail — the stream ended mid-frame."""
        return len(self._buf)


def write_frame(frame: Frame) -> bytes:
    """Alias kept for symmetry with StreamFramer on the send side."""
    return encode(frame)
