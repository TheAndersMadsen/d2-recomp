#!/usr/bin/env python3
"""d2s_meta.py — blob-derived character metadata (realm slice 2).

ADOPTION §6: our realm stores characters as .d2s BLOBS (the files our own
writer `runtime/src/d2s.c` emits — the deliberate opposite of d2o's JSON
saves), and derives the listChars/charSelect metadata FROM the blob: name,
class, level, hardcore/expansion status flags.

Format facts are the ones this tree already pins — `runtime/include/d2r/
d2s.h`, `docs/research/formats.md` §8, and the offsets `tools/fleet/
run_postmortem.py` verifies against the oracle `runtime/src/d2s.c` and real
fleet saves (this module is the shared parser that module and wp_check.py
can adopt later; no second decoder is written — the same offsets, one home):

    u32  magic 0xAA55AA55   @0x00
    u32  version (96)       @0x04   v96 = 1.10..1.14d (d2s.h scope)
    u32  file size          @0x08   == len(file)
    u32  checksum           @0x0C   rotate-left sum (d2r_d2s_checksum)
    u32  active weapon      @0x10
    char name[16]           @0x14   NUL-padded ASCII
    u8   status             @0x24   bit2 (0x04) hardcore, bit3 (0x08) died,
                                    bit5 (0x20) expansion
    u8   progression        @0x25
    u8   class              @0x28   0 Amazon .. 6 Assassin (d2s.h)
    u8   level              @0x2B
    u32  created / saved    @0x30 / @0x34   time() at first create / last save

UNPINNED (TODO, ADOPTION §9 Q7): the ladder flag. No .d2s status bit is
pinned anywhere in this tree, so ladder is NOT blob-derived here — the realm
carries it as the creation-intent flag from the pinned createChar request.
`convertChar`'s status rewrite is likewise deferred until the flag semantics
are verified (§9 Q7).

`synthetic_save()` builds a 765-byte header-only carrier blob from these
documented facts — for tests and the loopback harness ONLY. It is NOT a
game-loadable save (no stats/skills/item bodies); real blobs come from the
game's own writer. No Blizzard bytes ever enter tracked files (the .d2s
extension is repo-guard-blocked anyway, tools/repo_guard.py).

Stdlib only; clean-room per docs/LEGAL.md.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass
from typing import Optional

# --- pinned layout (see module docstring for provenance) -------------------
D2S_MAGIC = 0xAA55AA55
D2S_VERSION = 96
D2S_HEADER_SIZE = 765          # d2r/d2s.h D2R_D2S_HEADER_SIZE
OFF_VERSION = 0x04
OFF_SIZE = 0x08
OFF_CHECKSUM = 0x0C
OFF_NAME = 0x14
NAME_LEN = 16                  # NUL-padded, not always terminated
D2S_MAX_NAME = 15              # d2s.h D2R_D2S_MAX_NAME: the game's own cap
OFF_STATUS = 0x24
OFF_CLASS = 0x28
OFF_LEVEL = 0x2B
OFF_CREATED = 0x30
OFF_SAVED = 0x34

# status byte @0x24 — bit2 hardcore, bit3 died, bit5 expansion (d2s.h:147).
STATUS_HARDCORE = 0x04
STATUS_DIED = 0x08
STATUS_EXPANSION = 0x20

# d2s.h: "0 Amazon .. 6 Assassin"; run_postmortem.py pins the same names.
CLASSES = ("Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian",
           "Druid", "Assassin")
# Our wire codes for the pinned `cls` field (createChar sample uses "pal");
# the D2 class token order, our adoption choice for the chars element.
CLASS_CODES = ("ama", "sor", "nec", "pal", "bar", "dru", "ass")


class D2sMetaError(ValueError):
    """The blob is not a well-formed v96 .d2s (d2r_d2s_verify's refusals)."""


def class_name(cls_id: int) -> str:
    if not 0 <= cls_id < len(CLASSES):
        raise D2sMetaError(f"class id {cls_id} outside 0..{len(CLASSES) - 1}")
    return CLASSES[cls_id]


def class_code(cls_id: int) -> str:
    if not 0 <= cls_id < len(CLASS_CODES):
        raise D2sMetaError(f"class id {cls_id} outside 0..{len(CLASS_CODES) - 1}")
    return CLASS_CODES[cls_id]


def checksum(data: bytes) -> int:
    """The v96 checksum: sum = rotl32(sum, 1) + byte over the whole file
    with bytes 0x0C..0x0F read as zero (d2r_d2s_checksum, byte-exact)."""
    sum_ = 0
    for i, b in enumerate(data):
        if OFF_CHECKSUM <= i < OFF_CHECKSUM + 4:
            b = 0
        sum_ = ((sum_ << 1) | (sum_ >> 31)) & 0xFFFFFFFF
        sum_ = (sum_ + b) & 0xFFFFFFFF
    return sum_


@dataclass(frozen=True)
class D2sMeta:
    """The metadata the realm derives from one .d2s blob."""

    name: str
    cls: int                 # 0..6, the raw header byte
    level: int
    hardcore: bool
    died: bool
    expansion: bool
    version: int = D2S_VERSION
    created: int = 0         # u32 time() at creation (0 in synthetic blobs)
    saved: int = 0           # u32 time() at last save
    size_bytes: int = 0
    checksum_ok: bool = True

    @property
    def class_name(self) -> str:
        return class_name(self.cls)

    @property
    def class_code(self) -> str:
        return class_code(self.cls)

    def envelope(self, *, ladder: bool = False) -> dict:
        """The chars[]/charSelected.char element (pinned by ADOPTION §6 for
        slice 2): blob-derived fields, plus the realm-side creation-intent
        `ladder` flag (no pinned .d2s bit — TODO §9 Q7)."""
        return {"name": self.name, "cls": self.class_code,
                "level": self.level, "hardcore": self.hardcore,
                "expansion": self.expansion, "ladder": ladder}


def parse_meta(data: bytes, *, verify_checksum: bool = True) -> D2sMeta:
    """Strictly validate a .d2s blob and derive its metadata.

    Mirrors d2r_d2s_verify's refusals: full 765-byte header present, magic,
    version 96, declared size == actual length, checksum valid — and the
    name field must hold a name the game's own cap allows (1..15 ASCII
    chars, D2R_D2S_MAX_NAME + formats.md §8 "NUL-padded ASCII"). The
    checksum walk is over the WHOLE blob, so realm-stored chars are exactly
    files the game's own loader would accept.
    """
    raw = bytes(data)
    if len(raw) < D2S_HEADER_SIZE:
        raise D2sMetaError(f"truncated header: {len(raw)} < {D2S_HEADER_SIZE}")
    (magic,) = struct.unpack_from("<I", raw, 0)
    if magic != D2S_MAGIC:
        raise D2sMetaError(f"bad magic 0x{magic:08x} != 0x{D2S_MAGIC:08x}")
    (version, declared_size) = struct.unpack_from("<II", raw, OFF_VERSION)
    if version != D2S_VERSION:
        raise D2sMetaError(f"unsupported version {version} != {D2S_VERSION}")
    if declared_size != len(raw):
        raise D2sMetaError(
            f"size field {declared_size} != actual {len(raw)}")
    checksum_ok = checksum(raw) == struct.unpack_from("<I", raw,
                                                      OFF_CHECKSUM)[0]
    if verify_checksum and not checksum_ok:
        raise D2sMetaError("checksum mismatch")

    name_bytes = raw[OFF_NAME:OFF_NAME + NAME_LEN].split(b"\x00", 1)[0]
    if not name_bytes or len(name_bytes) > D2S_MAX_NAME:
        # An all-NUL field or a 16-byte unterminated name is no legal char
        # name (the 16th byte stays the NUL) — refuse it at intake, like
        # every other header leg, instead of storing a nameless/overlong
        # record the wire element would carry verbatim.
        raise D2sMetaError(
            f"name must be 1..{D2S_MAX_NAME} ASCII chars, got "
            f"{len(name_bytes)} name bytes")
    try:
        name = name_bytes.decode("ascii")
    except UnicodeDecodeError:
        # 8-bit bytes would silently mangle to U+FFFD here — two distinct
        # blobs could then collide on one derived name. Refuse instead.
        raise D2sMetaError(
            f"name is not ASCII: {name_bytes!r}") from None
    status = raw[OFF_STATUS]
    (created, saved) = struct.unpack_from("<II", raw, OFF_CREATED)
    return D2sMeta(name=name, cls=raw[OFF_CLASS], level=raw[OFF_LEVEL],
                   hardcore=bool(status & STATUS_HARDCORE),
                   died=bool(status & STATUS_DIED),
                   expansion=bool(status & STATUS_EXPANSION),
                   version=version, created=created, saved=saved,
                   size_bytes=len(raw), checksum_ok=checksum_ok)


def synthetic_save(name: str, cls: int, *, level: int = 1,
                   hardcore: bool = False, expansion: bool = True,
                   created: int = 0, saved: int = 0) -> bytes:
    """A 765-byte header-only SYNTHETIC .d2s carrier (tests/harness only —
    see module docstring: not a game-loadable save). Status carries exactly
    the pinned bits; every other header byte is zero; the checksum is fixed
    up so the blob passes parse_meta (and the game's own verify shape)."""
    if not name or len(name.encode("ascii", errors="strict")) > NAME_LEN - 1:
        # D2 character names are 1..15 chars — the 16th byte stays the NUL
        # (d2s.h: "NUL-padded, not always terminated"; the game's own cap).
        raise D2sMetaError(
            f"name {name!r} must be 1..{NAME_LEN - 1} ASCII chars")
    name_bytes = name.encode("ascii")
    class_name(cls)  # range check
    if not 0 <= level <= 0xFF:
        raise D2sMetaError(f"level {level} outside u8 range")

    buf = bytearray(D2S_HEADER_SIZE)
    struct.pack_into("<IIII", buf, 0, D2S_MAGIC, D2S_VERSION,
                     D2S_HEADER_SIZE, 0)  # checksum fixed below
    buf[OFF_NAME:OFF_NAME + len(name_bytes)] = name_bytes
    status = 0
    if hardcore:
        status |= STATUS_HARDCORE
    if expansion:
        status |= STATUS_EXPANSION
    buf[OFF_STATUS] = status
    buf[OFF_CLASS] = cls
    buf[OFF_LEVEL] = level
    struct.pack_into("<II", buf, OFF_CREATED, created & 0xFFFFFFFF,
                     saved & 0xFFFFFFFF)
    struct.pack_into("<I", buf, OFF_CHECKSUM, checksum(bytes(buf)))
    return bytes(buf)


if __name__ == "__main__":
    blob = synthetic_save("FleetHero", 4, level=1, hardcore=False,
                          expansion=True)
    meta = parse_meta(blob)
    assert meta.name == "FleetHero" and meta.cls == 4 and meta.level == 1
    assert meta.class_name == "Barbarian" and meta.class_code == "bar"
    assert meta.expansion and not meta.hardcore and not meta.died
    assert meta.envelope(ladder=True) == {
        "name": "FleetHero", "cls": "bar", "level": 1, "hardcore": False,
        "expansion": True, "ladder": True}
    corrupt = bytearray(blob)
    corrupt[OFF_LEVEL] ^= 0xFF
    try:
        parse_meta(bytes(corrupt))
        raise SystemExit("corrupt blob accepted")
    except D2sMetaError:
        pass
    print("d2s_meta: self-check ok "
          f"({len(CLASSES)} classes, status bits "
          f"hc=0x{STATUS_HARDCORE:02x} died=0x{STATUS_DIED:02x} "
          f"exp=0x{STATUS_EXPANSION:02x})")
