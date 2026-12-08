#!/usr/bin/env python3
"""Convert a binary PPM (P6, maxval 255) shot to PNG. Standard library only.

Shots stay private run evidence under build/; this tool only re-encodes them.
"""
import struct
import sys
import zlib
from pathlib import Path


def read_ppm(data: bytes):
    """Return (width, height, rgb bytes) of a P6 PPM with maxval 255."""
    fields, pos = [], 0
    while len(fields) < 4:
        while pos < len(data) and data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            while pos < len(data) and data[pos:pos + 1] != b"\n":
                pos += 1
            continue
        start = pos
        while pos < len(data) and not data[pos:pos + 1].isspace():
            pos += 1
        if start == pos:
            raise ValueError("truncated PPM header")
        fields.append(data[start:pos])
    if fields[0] != b"P6" or fields[3] != b"255":
        raise ValueError("only P6 maxval 255 is supported")
    width, height = int(fields[1]), int(fields[2])
    pos += 1  # single whitespace after maxval
    rgb = data[pos:pos + width * height * 3]
    if width <= 0 or height <= 0 or len(rgb) != width * height * 3:
        raise ValueError("bad PPM geometry or truncated pixels")
    return width, height, rgb


def png_bytes(width: int, height: int, rgb: bytes) -> bytes:
    def chunk(kind: bytes, body: bytes) -> bytes:
        crc = zlib.crc32(kind + body) & 0xFFFFFFFF
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", crc)

    stride = width * 3
    raw = b"".join(b"\x00" + rgb[y * stride:(y + 1) * stride] for y in range(height))
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def convert(src: Path, dst: Path) -> Path:
    width, height, rgb = read_ppm(src.read_bytes())
    dst.write_bytes(png_bytes(width, height, rgb))
    return dst


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) not in (1, 2):
        print("usage: ppm2png.py SHOT.ppm [OUT.png]", file=sys.stderr)
        return 2
    src = Path(argv[0])
    dst = Path(argv[1]) if len(argv) == 2 else src.with_suffix(".png")
    print(convert(src, dst))
    return 0


if __name__ == "__main__":
    sys.exit(main())
