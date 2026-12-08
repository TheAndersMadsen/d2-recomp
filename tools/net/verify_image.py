#!/usr/bin/env python3
"""Verify published protocol facts against private images, without dumping bytes."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

from dissect import PROFILE, ROOT, Huffman, image_table

sys.path.insert(0, str(ROOT / "tools/recomp"))
from pe import PEImage


def region(pe, address, size):
    offset = pe.rva_to_offset(address - pe.image_base)
    data = pe.data[offset:offset + size]
    if len(data) != size:
        raise ValueError("short image region")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--compare-114d", type=Path)
    args = parser.parse_args()
    try:
        lengths = image_table(args.image)  # Also validates hash.
        Huffman(list(lengths))
        pe = PEImage.from_file(str(args.image))
        print("1.14b SHA256:", PROFILE["image_sha256"])
        for direction, table in PROFILE["tables"].items():
            expected = list(table["packets"].values())
            actual = struct.unpack("<" + "i" * len(expected),
                                   region(pe, int(table["address"], 16), 4 * len(expected)))
            if list(actual) != expected:
                raise ValueError(f"{direction} packet sizes differ")
            print(f"{direction}: {len(expected)} packet sizes match at {table['address']}")
        print("Huffman: 256 private lengths form a complete canonical tree at 0x707778")
        facts = json.loads((ROOT / "metadata/net/functions_114b.json").read_text())
        for table in facts["handler_tables"]:
            count = 0
            for index in range(table["count"]):
                address = struct.unpack("<I", region(pe, int(table["address"], 16)
                                                     + index * table["stride"], 4))[0]
                if address:
                    if not any(s.chars & 0x20000000 and
                               s.contains_rva(address - pe.image_base) for s in pe.sections):
                        raise ValueError("handler points outside executable sections")
                    count += 1
            print(f"{table['direction']} handler table: {count}/{table['count']} nonnull "
                  f"targets in executable sections at {table['address']}")
        if args.compare_114d:
            other = PEImage.from_file(str(args.compare_114d))
            print("Comparison image SHA256:", hashlib.sha256(other.data).hexdigest())
            for name, bva, dva, size in (("S>C sizes", 0x72e958, 0x730ae8, 724),
                                       ("C>S sizes", 0x72ec30, 0x730dc0, 452),
                                       ("Huffman lengths", 0x707778, 0x7076c0, 256)):
                if region(pe, bva, size) != region(other, dva, size):
                    raise ValueError(f"1.14b/1.14d {name} differ")
                print(f"1.14b/1.14d {name}: identical")
        print("PASS: static facts verified; no live interoperability claim")
    except (OSError, ValueError) as error:
        print(f"verify_image: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
