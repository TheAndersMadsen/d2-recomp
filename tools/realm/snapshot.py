#!/usr/bin/env python3
"""snapshot.py — the 0x53 world-snapshot codec, 16 B/unit (realm slice 1).

Fully byte-pinned by the protocol spec (BUNDLES §1.7.4) — the ONE binary
frame format the research doc freezes verbatim, and the piece ADOPTION §4
adopts as-is (frozen shape; the FIELDS' sources are our pinned accessors):

    offset size  field
    0      1     magic 0x53 ('S')
    1      4     tick (u32 LE)
    5      2     unitCount (u16 LE)
    7      16xN  units:
      +0   4     id (u32)
      +4   2     x, fixed-point /16 (subtile precision, u16)
      +6   2     y, /16
      +8   1     direction (0..63, D2's 64-dir space)
      +9   1     mode (index into the pinned 23-name D2 mode enum)
      +10  2     anim frame (u16)
      +12  1     animRate << 2
      +13  1     hp fraction (0..255)
      +14  1     flags

    -> 7 + 16N bytes; ~200-600 B/tick for a typical screen (§1.7.4).

TODO(offsets) — the ONE unpinned byte, ADOPTION §9 Q1:
      +15  1     (unnamed in the spec: fields sum to 15). Reserved/zero
                 in our encoder until confirmed against a live server.

Events carry everything semantic; snapshots carry only motion/life (§1.7.4).

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

import struct
from dataclasses import dataclass

SNAPSHOT_MAGIC = 0x53
HEADER_SIZE = 7  # magic + u32 tick + u16 unitCount
RECORD_SIZE = 16  # per-unit record; +15 reserved (TODO, ADOPTION §9 Q1)
RESERVED_OFFSET = 15  # TODO(offsets): unnamed 16th record byte

# The pinned D2 unit-mode enum (BUNDLES §1.7.4), index = wire value.
MODE_NAMES = (
    "NU", "WL", "RN", "GH", "TN", "TW", "A1", "A2", "BL", "SC", "TH",
    "KK", "S1", "S2", "S3", "S4", "DT", "DD", "SQ", "KB", "OP", "ON", "S5",
)
MODE_INDEX = {name: i for i, name in enumerate(MODE_NAMES)}

MAX_DIRECTION = 63  # D2's 64-dir space
ANIM_RATE_SHIFT = 2  # wire field is animRate << 2
MAX_ANIM_RATE = 0xFF >> ANIM_RATE_SHIFT  # 63, so the shifted byte fits


class SnapshotError(ValueError):
    """Malformed or out-of-range snapshot data."""


@dataclass(frozen=True)
class UnitState:
    """One unit's motion/life record (the 16-byte wire record, decoded)."""

    id: int
    x: int  # /16 fixed-point subtiles, u16
    y: int
    direction: int  # 0..63
    mode: int  # index into MODE_NAMES
    frame: int  # anim frame, u16
    anim_rate_x4: int  # animRate << 2, u8
    hp: int  # fraction 0..255
    flags: int
    reserved: int = 0  # TODO(offsets) wire +15: unnamed in the spec

    def mode_name(self) -> str:
        return MODE_NAMES[self.mode]

    @staticmethod
    def of(unit_id: int, x: int, y: int, direction: int, mode, frame: int,
           anim_rate: int, hp: int, flags: int) -> "UnitState":
        """Build from an UNSHIFTED anim rate and a mode name or index."""
        mode_idx = MODE_INDEX[mode] if isinstance(mode, str) else mode
        if not 0 <= anim_rate <= MAX_ANIM_RATE:
            raise SnapshotError(f"animRate {anim_rate} out of range "
                                f"0..{MAX_ANIM_RATE} (shifted by {ANIM_RATE_SHIFT})")
        return UnitState(unit_id, x, y, direction, mode_idx, frame,
                         anim_rate << ANIM_RATE_SHIFT, hp, flags)


def quantize_hp(life: int, max_life: int) -> int:
    """life/maxLife -> 0..255 fraction (ADOPTION §4: host-side quantize).

    TODO: rounding mode unpinned — we use round-half; revisit only if a
    behavioral diff against a reference server ever shows it matters.
    """
    if max_life <= 0:
        raise SnapshotError(f"maxLife must be positive, got {max_life}")
    life = max(0, min(int(life), int(max_life)))
    return int(round(255 * life / max_life))


def subtiles_to_fixed(subtiles: int) -> int:
    """Whole subtiles -> the /16 fixed-point wire value (x << 4).

    TODO(offsets), ADOPTION §9 Q5: our accessors return whole subtiles; the
    1/16 fraction lives in the path struct's fixed-point low bits, whose
    exact offsets are not pinned yet — until then callers pass integers.
    """
    if not 0 <= subtiles <= 0xFFFF >> 4:
        raise SnapshotError(f"subtile coordinate {subtiles} exceeds u16/16 range")
    return subtiles << 4


def encode_snapshot(tick: int, units) -> bytes:
    """Encode one tick's snapshot: 7 + 16N bytes (BUNDLES §1.7.4)."""
    if not 0 <= tick <= 0xFFFFFFFF:
        raise SnapshotError(f"tick {tick} out of u32 range")
    units = list(units)
    if len(units) > 0xFFFF:
        raise SnapshotError(f"unitCount {len(units)} out of u16 range")
    out = bytearray()
    out += struct.pack("<B", SNAPSHOT_MAGIC)
    out += struct.pack("<I", tick)
    out += struct.pack("<H", len(units))
    for u in units:
        _validate_unit(u)
        out += struct.pack("<IHHBBHBBBB",
                           u.id, u.x, u.y, u.direction, u.mode,
                           u.frame, u.anim_rate_x4, u.hp, u.flags,
                           u.reserved)
    return bytes(out)


def _validate_unit(u: UnitState) -> None:
    if not 0 <= u.id <= 0xFFFFFFFF:
        raise SnapshotError(f"id {u.id} out of u32 range")
    for name, value in (("x", u.x), ("y", u.y)):
        if not 0 <= value <= 0xFFFF:
            raise SnapshotError(f"{name} {value} out of u16 range")
    if not 0 <= u.direction <= MAX_DIRECTION:
        raise SnapshotError(f"direction {u.direction} out of 0..{MAX_DIRECTION}")
    if not 0 <= u.mode < len(MODE_NAMES):
        raise SnapshotError(f"mode index {u.mode} outside the pinned enum")
    if not 0 <= u.frame <= 0xFFFF:
        raise SnapshotError(f"frame {u.frame} out of u16 range")
    if not 0 <= u.anim_rate_x4 <= 0xFF:
        raise SnapshotError(f"animRate<<2 {u.anim_rate_x4} out of u8 range")
    if not 0 <= u.hp <= 0xFF:
        raise SnapshotError(f"hp fraction {u.hp} out of 0..255")
    if not 0 <= u.flags <= 0xFF:
        raise SnapshotError(f"flags {u.flags} out of u8 range")
    if not 0 <= u.reserved <= 0xFF:
        raise SnapshotError(f"reserved byte {u.reserved} out of u8 range")


def decode_snapshot(data: bytes) -> tuple[int, list[UnitState]]:
    """Decode 7 + 16N bytes -> (tick, units). Strict: exact size, valid enum."""
    raw = bytes(data)
    if len(raw) < HEADER_SIZE:
        raise SnapshotError(f"truncated header: {len(raw)} < {HEADER_SIZE}")
    magic = raw[0]
    if magic != SNAPSHOT_MAGIC:
        raise SnapshotError(f"bad magic 0x{magic:02x} != 0x{SNAPSHOT_MAGIC:02x}")
    tick, count = struct.unpack_from("<IH", raw, 1)
    expected = HEADER_SIZE + count * RECORD_SIZE
    if len(raw) != expected:
        raise SnapshotError(f"size {len(raw)} != 7 + 16*{count} for declared count")
    units = []
    off = HEADER_SIZE
    for _ in range(count):
        (uid, x, y, direction, mode, frame, rate_x4, hp, flags,
         reserved) = struct.unpack_from("<IHHBBHBBBB", raw, off)
        unit = UnitState(uid, x, y, direction, mode, frame, rate_x4, hp,
                         flags, reserved)
        _validate_unit(unit)
        units.append(unit)
        off += RECORD_SIZE
    return tick, units


if __name__ == "__main__":
    u = UnitState.of(0xDEADBEEF, subtiles_to_fixed(107), subtiles_to_fixed(84),
                     31, "WL", 12, anim_rate=40, hp=quantize_hp(77, 128),
                     flags=0x01)
    wire = encode_snapshot(1234, [u, u])
    assert len(wire) == 7 + 16 * 2
    tick, back = decode_snapshot(wire)
    assert tick == 1234 and back[0] == u and wire[0] == 0x53
    print("snapshot: self-check ok "
          f"({len(MODE_NAMES)} pinned modes, {len(wire)} B/tick sample)")
