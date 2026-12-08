#!/usr/bin/env python3
"""dc6_encode.py — independent Diablo II DC6 re-encoder with byte-parity proof.

Fleet lane glm2-dc6-roundtrip (wave 44). Stdlib only, deterministic. This is
a clean-room implementation from docs/research/formats.md §1 cross-checked
against runtime/src/dc6.c behavior; no Blizzard code or bytes were read
beyond the format layout facts.

The decoder is STRICT and mirrors runtime/src/dc6.c exactly (same caps, same
error conditions) so that "decodes here" == "decodes in the C runtime". The
encoder reproduces the original Blizzard scanline encoding byte-for-byte.
Its rules were pinned empirically against a 684-file real corpus (see
docs/fleet/DC6_ROUNDTRIP.md) and are:

  R1  Trailing transparency is never emitted: a scanline's encoding stops
      after its last opaque pixel (rows usually end before Width).
  R2  Runs cap at 127 pixels; longer runs split into 127-pixel chunks plus
      a remainder chunk (transparent control byte = 0x80 | chunk).
  R3  A scanline with no opaque pixels encodes as a bare 0x80 end marker.
  R4  Scanlines are stored bottom-up when Flipped==0, top-down when
      Flipped==1; x always walks left -> right.
  R5  All metadata passes through verbatim: version/flags/encoding, the
      4-byte file terminator filler (observed 0xEE-filled, 0xCD-filled and
      zeroed variants), the frame-pointer table (duplicates preserved),
      per-frame Unknown/NextBlock words, and each frame's 3-byte tail.
  R6  Unique frames are re-serialized in ascending original-offset order
      with no inter-frame padding; the pointer table keeps its original
      values so a byte-exact re-encode also reproduces the layout.

Decode → re-encode is byte-exact on every strictly-decodable file of the
reference corpus (679/679; 5 further files are rejected by the strict
decoder exactly as runtime dc6.c rejects them — classified, not silently
dropped).

CLI:
  python3 tools/dc6_encode.py roundtrip FILE...|--tree DIR [--report OUT.jsonl]
      Decode + re-encode + byte-compare. Prints one line per file and a
      summary; exits 0 iff every file is EXACT (decode-rejected files
      count as non-exact, with the named root cause in the report).
  python3 tools/dc6_encode.py info FILE
      Print header/frame structure facts (no pixel data).
"""
from __future__ import annotations

import argparse
import json
import os
import struct
import sys
from dataclasses import dataclass, field
from typing import List, Optional

# Transparency sentinel: a decoded pixel is either a palette index (0..255)
# or TRANSP. Opaque pixels carrying index 0 stay opaque — the sentinel keeps
# the roundtrip lossless where a plain 0-filled buffer would not be.
TRANSP = -1

MAX_FRAME_POINTERS = 65536  # D2R_DC6_MAX_FRAME_POINTERS (runtime/include/d2r/dc6.h)
MAX_DIM = 65535             # D2R_DC6_MAX_DIM

EOL = 0x80          # scanline terminator control byte
MAX_RUN = 127       # longest run one control byte can carry


class Dc6Error(Exception):
    """Strict-parse or strict-decode rejection, mirroring runtime dc6.c."""

    def __init__(self, where: str, detail: str):
        super().__init__(f"{where}: {detail}")
        self.where = where
        self.detail = detail

    @property
    def code(self) -> str:
        """Coarse bucket matching the D2R_DC6_ERR_* families."""
        if self.where in ("parse", "frame"):
            if "count" in self.detail:
                return "BAD_COUNT"
            if "pointer" in self.detail:
                return "BAD_POINTER"
            if "dimension" in self.detail:
                return "BAD_DIM"
            return "TRUNCATED"
        return "OVERFLOW"


# ---------------------------------------------------------------- format ---


@dataclass
class Frame:
    offset: int          # file offset of the frame header
    flipped: int         # 0 = scanlines stored bottom-up, 1 = top-down
    width: int
    height: int
    offset_x: int
    offset_y: int
    unknown: int         # passed through verbatim
    next_block: int      # passed through verbatim
    length: int          # RLE byte count (excludes the 3-byte tail)
    rle_off: int         # file offset of the RLE bytes
    tail: bytes = b""    # the 3 bytes after the RLE (format-level terminator)


@dataclass
class Dc6:
    version: int
    flags: int
    encoding: int
    terminator: bytes    # 4-byte filler after Encoding, verbatim
    directions: int
    frames_per_direction: int
    pointers: List[int] = field(default_factory=list)
    frames: List[Frame] = field(default_factory=list)  # unique, offset order


def _u32(d: bytes, o: int) -> int:
    return struct.unpack_from("<I", d, o)[0]


def _i32(d: bytes, o: int) -> int:
    return struct.unpack_from("<i", d, o)[0]


def parse(data: bytes) -> Dc6:
    """Strict header/pointer/frame-header walk (bounds-checked throughout)."""
    if len(data) < 0x18:
        raise Dc6Error("parse", f"truncated: {len(data)} < 24 header bytes")
    dc = Dc6(version=_i32(data, 0x00), flags=_u32(data, 0x04),
             encoding=_u32(data, 0x08), terminator=data[0x0C:0x10],
             directions=_u32(data, 0x10), frames_per_direction=_u32(data, 0x14))
    count = dc.directions * dc.frames_per_direction
    if count == 0 or count > MAX_FRAME_POINTERS:
        raise Dc6Error("parse", f"absurd direction/frame count {count}")
    table_end = 0x18 + 4 * count
    if table_end > len(data):
        raise Dc6Error("parse", "truncated pointer table")
    dc.pointers = [_u32(data, 0x18 + 4 * i) for i in range(count)]

    for p in sorted(set(dc.pointers)):
        if p >= len(data):
            raise Dc6Error("frame", f"pointer 0x{p:X} outside buffer")
        if len(data) - p < 32:
            raise Dc6Error("frame", f"truncated frame header at 0x{p:X}")
        fr = Frame(offset=p, flipped=_u32(data, p), width=_u32(data, p + 4),
                   height=_u32(data, p + 8), offset_x=_i32(data, p + 12),
                   offset_y=_i32(data, p + 16), unknown=_u32(data, p + 20),
                   next_block=_u32(data, p + 24), length=_u32(data, p + 28),
                   rle_off=p + 32)
        if fr.width == 0 or fr.height == 0 or fr.width > MAX_DIM or fr.height > MAX_DIM:
            raise Dc6Error("frame", f"bad dimensions {fr.width}x{fr.height}")
        if fr.rle_off + fr.length + 3 > len(data):
            raise Dc6Error("frame", f"truncated frame data at 0x{p:X}")
        fr.tail = data[fr.rle_off + fr.length:fr.rle_off + fr.length + 3]
        dc.frames.append(fr)
    return dc


# --------------------------------------------------------------- decode ---


def decode_frame(data: bytes, fr: Frame) -> List[List[int]]:
    """Strict RLE decode to rows[height][width]; transparent pixels are TRANSP.

    Mirrors d2r_dc6_decode_frame: bottom-up storage when Flipped==0, x
    overflow and RLE-budget exhaustion are hard errors, and the final EOL
    terminates the frame.
    """
    w, h = fr.width, fr.height
    rows: List[List[int]] = [[TRANSP] * w for _ in range(h)]
    rle = data[fr.rle_off:fr.rle_off + fr.length]
    pos = 0
    if fr.flipped:
        y, y_last, step = 0, h - 1, 1
    else:
        y, y_last, step = h - 1, 0, -1
    x = 0
    row = rows[y]

    def take() -> int:
        nonlocal pos
        if pos >= len(rle):
            raise Dc6Error("decode", "rle budget exhausted before final EOL")
        b = rle[pos]
        pos += 1
        return b

    while True:
        b = take()
        if b == EOL:
            if y == y_last:
                break
            y += step
            x = 0
            row = rows[y]
            continue
        if b & 0x80:  # transparent run: no payload
            x += b & 0x7F
            if x > w:
                raise Dc6Error(
                    "decode",
                    f"transparent run overruns width ({x} > {w}) "
                    f"at rle byte {pos - 1}")
        else:         # opaque run: b payload bytes follow
            if x + b > w:
                raise Dc6Error(
                    "decode",
                    f"opaque run overruns width ({x + b} > {w}) "
                    f"at rle byte {pos - 1}")
            if pos + b > len(rle):
                raise Dc6Error("decode", "opaque run exceeds rle budget")
            row[x:x + b] = rle[pos:pos + b]
            pos += b
            x += b
    return rows


# --------------------------------------------------------------- encode ---


def encode_scanline(row: List[int]) -> bytes:
    """Blizzard scanline encoding, rules R1-R3."""
    out = bytearray()
    w = len(row)
    x = 0
    while x < w:
        if row[x] == TRANSP:
            n = 0
            while n < w - x and row[x + n] == TRANSP:
                n += 1
            if x + n >= w:
                break  # R1: trailing transparency never emitted
            r = n
            while r > MAX_RUN:  # R2
                out.append(0xFF)
                r -= MAX_RUN
            out.append(0x80 | r)
            x += n
        else:
            n = 0
            while n < min(MAX_RUN, w - x) and row[x + n] != TRANSP:
                n += 1
            out.append(n)  # R2: n <= 127
            for k in range(n):
                out.append(row[x + k] & 0xFF)
            x += n
    out.append(EOL)  # R3 covers the all-transparent row (out is just EOL)
    return bytes(out)


def encode_frame(rows: List[List[int]], flipped: int) -> bytes:
    """RLE-encode whole frame pixels; rows are in display order (0 = top)."""
    out = bytearray()
    order = range(len(rows)) if flipped else range(len(rows) - 1, -1, -1)
    for y in order:
        out += encode_scanline(rows[y])
    return bytes(out)


def encode_file(dc: Dc6, pixels: List[List[List[int]]]) -> bytes:
    """Structure-preserving re-serialization (rules R5-R6).

    `pixels[i]` is the display-order row buffer of dc.frames[i]. The pointer
    table is copied verbatim, so byte parity holds whenever every frame
    re-encodes to its original RLE stream.
    """
    out = bytearray()
    out += struct.pack("<ii", dc.version, dc.flags)
    out += struct.pack("<I", dc.encoding)
    out += dc.terminator
    out += struct.pack("<ii", dc.directions, dc.frames_per_direction)
    out += struct.pack(f"<{len(dc.pointers)}I", *dc.pointers)
    for fr, px in zip(dc.frames, pixels):
        rle = encode_frame(px, fr.flipped)
        out += struct.pack("<iiiii", fr.flipped, fr.width, fr.height,
                           fr.offset_x, fr.offset_y)
        out += struct.pack("<III", fr.unknown, fr.next_block, len(rle))
        out += rle
        out += fr.tail
    return bytes(out)


# ------------------------------------------------------------ roundtrip ---


def _fnv1a64(b: bytes) -> int:
    h = 0xCBF29CE484222325
    for c in b:
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def classify_decode_error(err: Dc6Error) -> str:
    """Named root causes for strict-decode rejections seen in the wild."""
    if "transparent run overruns width" in err.detail:
        return ("patch-era overhanging-transparency encoder: scanline runs "
                "extend past the declared frame width (strict decoders, "
                "including runtime dc6.c, reject the file)")
    if "opaque run overruns width" in err.detail:
        return ("overhanging-opaque scanline: run extent exceeds declared "
                "width (strict decoders reject)")
    return f"strict decode rejected: {err.where} ({err.detail})"


def roundtrip_bytes(data: bytes, name: str) -> dict:
    """One file's decode -> re-encode -> byte-compare report record."""
    rec: dict = {"file": name, "size": len(data)}
    try:
        dc = parse(data)
    except Dc6Error as e:
        rec.update(verdict="PARSE_REJECT", root_cause=classify_decode_error(e),
                   error=str(e))
        return rec
    rec["version"] = dc.version
    rec["flags"] = dc.flags
    rec["encoding"] = dc.encoding
    rec["terminator"] = dc.terminator.hex()
    rec["frame_pointers"] = len(dc.pointers)
    rec["unique_frames"] = len(dc.frames)
    try:
        pixels = [decode_frame(data, fr) for fr in dc.frames]
    except Dc6Error as e:
        rec.update(verdict="DECODE_REJECT", error=str(e),
                   root_cause=classify_decode_error(e))
        return rec
    # pixel-buffer digest with TRANSP mapped to 0 (comparable to the C
    # decoder's zero-filled buffer)
    h = 0xCBF29CE484222325

    def absorb(chunk: bytes) -> None:
        nonlocal h
        for c in chunk:
            h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF

    for px in pixels:
        absorb(bytes((0 if v == TRANSP else v) for r in px for v in r))
    rec["pixels_fnv1a64"] = f"{h:016X}"
    reencoded = encode_file(dc, pixels)
    rec["reencoded_size"] = len(reencoded)
    if reencoded == data:
        rec["verdict"] = "EXACT"
        return rec
    i = next((k for k in range(min(len(reencoded), len(data)))
              if reencoded[k] != data[k]), min(len(reencoded), len(data)))
    rec.update(verdict="BYTE_DIFF",
               first_diff_offset=i,
               orig_len=len(data), reencoded_len=len(reencoded),
               root_cause="re-encode byte mismatch (see first_diff_offset)")
    return rec


def roundtrip_path(path: str) -> dict:
    with open(path, "rb") as f:
        return roundtrip_bytes(f.read(), path)


# ------------------------------------------------------------------ CLI ---


def _iter_dc6(args) -> List[str]:
    files: List[str] = []
    if args.tree:
        for dirpath, _, names in os.walk(args.tree):
            for n in sorted(names):
                if n.lower().endswith(".dc6"):
                    files.append(os.path.join(dirpath, n))
    files.extend(args.files)
    return files


def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    rt = sub.add_parser("roundtrip", help="decode -> re-encode -> compare")
    rt.add_argument("files", nargs="*", help=".dc6 files")
    rt.add_argument("--tree", help="recurse a directory for .dc6 files")
    rt.add_argument("--report", help="write JSONL report here")

    info = sub.add_parser("info", help="print structure facts")
    info.add_argument("file")

    args = ap.parse_args(argv)

    if args.cmd == "info":
        with open(args.file, "rb") as f:
            data = f.read()
        dc = parse(data)
        print(f"{args.file}: version={dc.version} flags={dc.flags} "
              f"encoding={dc.encoding} terminator={dc.terminator.hex()} "
              f"dirs={dc.directions} fpd={dc.frames_per_direction} "
              f"pointers={len(dc.pointers)} unique_frames={len(dc.frames)}")
        for i, fr in enumerate(dc.frames):
            print(f"  [{i}] @0x{fr.offset:X} {fr.width}x{fr.height} "
                  f"flipped={fr.flipped} len={fr.length} "
                  f"tail={fr.tail.hex()}")
        return 0

    files = _iter_dc6(args)
    if not files:
        print("roundtrip: no input files", file=sys.stderr)
        return 2
    report_fh = open(args.report, "w") if args.report else None
    exact = reject = diff = 0
    try:
        for p in files:
            rec = roundtrip_path(p)
            if report_fh:
                report_fh.write(json.dumps(rec) + "\n")
            v = rec["verdict"]
            if v == "EXACT":
                exact += 1
            elif v == "BYTE_DIFF":
                diff += 1
                print(f"DIFF {p}: {rec.get('error', rec.get('root_cause'))}")
            else:
                reject += 1
                print(f"REJECT {p}: {rec.get('error')}")
    finally:
        if report_fh:
            report_fh.close()
    total = exact + reject + diff
    print(f"--- files={total} exact={exact} decode_rejected={reject} "
          f"byte_diff={diff} exact_pct={100.0 * exact / total:.3f}")
    return 0 if (reject == 0 and diff == 0) else 1


if __name__ == "__main__":
    sys.exit(main())
