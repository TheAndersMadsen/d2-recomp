#!/usr/bin/env python3
"""Self-test for pe.py: synthesize a minimal but well-formed PE32 image in
memory (with an export table, an import table and one base-relocation block),
then verify every parser path against expected values.

Run:  python3 tools/recomp/test_pe.py
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from pe import PEImage, PEError  # noqa: E402


def build_pe() -> bytes:
    """Construct a tiny PE32 image with import/export/reloc directories.

    Layout: headers in the first 0x400 bytes, then one raw section ".text"
    mapped at RVA 0x1000 / file offset 0x400. All directory tables live inside
    that section.
    """
    image_base = 0x00400000
    entry_rva = 0x1000
    sec_vaddr, sec_rawptr, sec_span = 0x1000, 0x400, 0x800
    body = bytearray(sec_span)  # raw section contents

    def put(rva: int, blob: bytes) -> None:
        off = rva - sec_vaddr
        assert 0 <= off and off + len(blob) <= sec_span, "layout overflow"
        body[off:off + len(blob)] = blob

    # ---- export directory at RVA 0x1000 (exports one symbol "FizzBuzz") ----
    put(0x1040, b"poc.dll\x00")                 # DLL name
    put(0x1060, b"FizzBuzz\x00")                # exported name
    put(0x1050, struct.pack("<I", 0x1080))      # AddressOfFunctions[0]
    put(0x1058, struct.pack("<I", 0x1060))      # AddressOfNames[0]
    put(0x106C, struct.pack("<H", 0))           # AddressOfNameOrdinals[0]
    put(0x1080, b"\xC3")                        # the "function": RET
    export_dir = struct.pack(
        "<IIHHIIIIIII",
        0,          # flags
        0,          # timestamp
        0, 0,       # version
        0x1040,     # name RVA ("poc.dll")
        1,          # ordinal base
        1,          # number of functions
        1,          # number of names
        0x1050,     # functions table
        0x1058,     # names table
        0x106C,     # ordinals table
    )
    put(0x1000, export_dir)

    # ---- import directory at RVA 0x1100: FOO.DLL!Alpha + ordinal 7 ----
    put(0x1128, b"FOO.DLL\x00")                  # dll name
    put(0x1130, struct.pack("<H", 0) + b"Alpha\x00")  # hint/name
    thunks = struct.pack("<III", 0x1130, 0x80000007, 0)
    put(0x1138, thunks)                          # OriginalFirstThunk array
    put(0x1144, thunks)                          # FirstThunk array
    descriptor = struct.pack("<IIIII", 0x1138, 0, 0, 0x1128, 0x1144)
    put(0x1100, descriptor + b"\x00" * 20)       # descriptor + terminator

    # ---- base relocation block at RVA 0x1200 ----
    reloc = struct.pack("<II", 0x1000, 12)       # page RVA, block size
    reloc += struct.pack("<HH", 0 << 12 | 0,     # IMAGE_REL_BASED_ABSOLUTE (pad)
                         3 << 12 | 0x50)         # IMAGE_REL_BASED_HIGHLOW @ +0x50
    put(0x1200, reloc)

    # ---- headers ----
    dos = bytearray(0x40)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 0x40)      # e_lfanew
    coff = struct.pack("<HHIIIHH",
                       0x014C,   # machine i386
                       1,        # one section
                       0x5F000000,  # timestamp
                       0, 0,     # symbol table
                       224,      # size of optional header (96 + 16 dirs * 8)
                       0x0102,   # characteristics: executable, dll
                       )
    dirs = [(0x1000, 0x80),   # export
            (0x1100, 0x28),   # import
            (0, 0), (0, 0), (0, 0),
            (0x1200, 12),     # basereloc
            ] + [(0, 0)] * 10
    # Optional header, exact PE32 field order (96 bytes + 16 data directories).
    optional = bytearray()
    optional += struct.pack("<HBB", 0x010B, 1, 0)              # Magic, linker ver
    optional += struct.pack("<III", 0x10, 0, 0)                # SizeOfCode, Init, Uninit
    optional += struct.pack("<III", entry_rva, 0x1000, 0x1000)  # Entry, BaseOfCode, BaseOfData
    optional += struct.pack("<II", image_base, 0x1000)          # ImageBase, SectionAlignment
    optional += struct.pack("<I", 0x200)                       # FileAlignment
    optional += struct.pack("<HHHHHH", 4, 0, 0, 0, 4, 0)       # OS ver, image ver, subsystem ver
    optional += struct.pack("<I", 0)                           # Win32VersionValue
    optional += struct.pack("<I", 0x2000)                      # SizeOfImage
    optional += struct.pack("<I", 0x400)                       # SizeOfHeaders
    optional += struct.pack("<IHH", 0, 3, 0)                   # CheckSum, Subsystem GUI, DllChar
    optional += struct.pack("<IIII", 0x100000, 0x1000, 0x100000, 0x1000)  # stacks/heaps
    optional += struct.pack("<II", 0, 16)                      # LoaderFlags, NumberOfRvaAndSizes
    for rva, size in dirs:
        optional += struct.pack("<II", rva, size)
    assert len(optional) == 224, f"optional header is {len(optional)} bytes"

    sect = struct.pack("<8sIIIIIIHHI",
                       b".text", sec_span, sec_vaddr, sec_span, sec_rawptr,
                       0, 0, 0, 0, 0x60000020)  # code, execute+read
    pe = b"PE\x00\x00" + coff + bytes(optional) + sect
    # Pad so the section's raw data truly begins at rawptr (0x400).
    pad = b"\x00" * (sec_rawptr - len(dos) - len(pe))
    assert len(pad) >= 0
    return bytes(dos) + pe + pad + bytes(body)


def expect_pe_error(data: bytes, label: str) -> None:
    try:
        PEImage(data)
    except PEError:
        return
    raise AssertionError(f"expected PEError for {label}")


def main() -> int:
    img = PEImage(build_pe())

    # Headers
    assert img.machine == 0x014C, hex(img.machine)
    assert img.entry_rva == 0x1000
    assert img.image_base == 0x00400000
    assert img.subsystem == 3, img.subsystem
    assert img.size_of_image == 0x2000
    assert img.nsections == 1
    assert img.sections[0].name == ".text"

    # RVA translation
    assert img.rva_to_offset(0x1000) == 0x400
    assert img.rva_to_offset(0x1080) == 0x480
    assert img.rva_to_offset(0x3C) == 0x3C          # header region
    assert img.rva_to_offset(0x200000) is None

    # Imports
    imports = img.imports()
    assert len(imports) == 1
    assert imports[0].dll == "FOO.DLL"
    assert imports[0].thunks == ["Alpha", 7], imports[0].thunks

    # Exports
    exports = img.exports()
    assert len(exports) == 1
    e = exports[0]
    assert e.ordinal == 1 and e.rva == 0x1080 and e.name == "FizzBuzz"
    assert e.forwarder is None

    # Relocations
    rel = img.relocations()
    assert rel == [(0x1000, [(0, 0), (3, 0x50)])], rel

    # Malformed inputs must raise PEError, not crash
    expect_pe_error(b"MZ\x00\x00", "tiny file")
    expect_pe_error(b"NO", "no MZ")

    print("test_pe: PASS (headers, sections, imports, exports, relocations)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
