#!/usr/bin/env python3
"""make_fib_pe.py — wrap the M0 fib program in a real PE32 image.

The M0 spike (lift_poc.py) proved the emit model with hand-assembled bytes at
image base 0x00400000. For M1 we need a PE that Ghidra can import so the same
program can be lifted THROUGH GHIDRA P-code instead of the hand decoder.

This file re-encodes the identical instruction sequence at VA 0x00401000
(image base 0x00400000, code section at RVA 0x1000, entry RVA 0x1000) with the
result slot moved to 0x00402000. All three position-sensitive immediates are
computed from the layout, never hand-patched:

  * two `call rel32`  -> rel = target - (site + 5)
  * one   `jl  rel8`  -> rel = target - (site + 2), range-checked
  * one   `A3 moffs32`-> result slot VA

The header builder follows test_pe.py's style (exact PE32 optional-header
field order). .text is one RWX section covering both the code and the result
slot, so the moffs store has a mapped home. As a self-check, the encoded bytes
must match lift_poc.program_bytes() everywhere except the four result-slot
bytes — proving the program is the same code, merely rebased.

Usage:
    python3 tools/recomp/make_fib_pe.py [--out build/fib.exe]
"""
from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from lift_poc import program_bytes as poc_program_bytes  # noqa: E402

IMAGE_BASE = 0x00400000   # preferred image base
CODE_RVA = 0x1000         # code section at RVA 0x1000 -> VA 0x00401000
ENTRY_RVA = 0x1000        # entry point = first byte of the code section
RESULT_RVA = 0x2000       # result slot at VA 0x00402000
SEC_VSIZE = 0x2000        # section spans RVA 0x1000..0x2FFF (code + slot)
SEC_RAWSIZE = 0x200       # initialized bytes: the code itself
SEC_RAWPTR = 0x400        # section data starts after one file-align page
SIZE_OF_IMAGE = 0x3000    # headers page + section (rounded to sec align)
FILE_ALIGN = 0x200
SEC_ALIGN = 0x1000

# IMAGE_SCN_CNT_CODE | MEM_EXECUTE | MEM_READ | MEM_WRITE (slot is written)
SEC_CHARS = 0x60000020 | 0x80000000 | 0x40000000


def fib_program_bytes(base_va: int, result_va: int) -> tuple[bytes, int]:
    """The lift_poc fib program, re-encoded at `base_va`.

    Same instruction sequence, same register convention (arg in EAX, result in
    EAX, EBX/ECX caller-volatile, callee saves EBX); every absolute or
    relative immediate derived from `base_va` / `result_va`.
    """
    start_addr = base_va
    fib_addr = base_va + 0x10       # after the 16-byte _start (asserted below)
    ret1_addr = base_va + 0x2D      # final `ret` of fib lands here

    _start = [
        ("mov_imm", "EAX", 10),     # mov eax, 10        ; 5 bytes
        ("call", fib_addr),         # call fib           ; 5 bytes
        ("mov_moffs", result_va),   # mov [result], eax  ; 5 bytes
        ("ret",),                   # ret                ; 1 byte
    ]
    fib = [
        ("cmp_imm8", "EAX", 2),     # cmp eax, 2         ; 3 bytes
        ("jl", ret1_addr),          # jl .ret1           ; 2 bytes
        ("push", "EBX"),            # push ebx
        ("mov_rr", "EBX", "EAX"),   # mov ebx, eax
        ("dec", "EAX"),             # dec eax
        ("call", fib_addr),         # call fib
        ("push", "EAX"),            # push eax           ; fib(n-1)
        ("dec", "EBX"),             # dec ebx            ; ebx = n-1
        ("dec", "EBX"),             # dec ebx            ; ebx = n-2
        ("mov_rr", "EAX", "EBX"),   # mov eax, ebx
        ("call", fib_addr),         # call fib
        ("pop", "ECX"),             # pop ecx
        ("add_rr", "EAX", "ECX"),   # add eax, ecx
        ("pop", "EBX"),             # pop ebx
        ("ret",),                   # ret
        ("ret",),                   # .ret1: ret
    ]
    reg = {"EAX": 0, "ECX": 1, "EDX": 2, "EBX": 3, "ESP": 4, "EBP": 5,
           "ESI": 6, "EDI": 7}

    def enc(entry: list[tuple], addr: int) -> bytearray:
        out = bytearray()
        for ins in entry:
            op = ins[0]
            if op == "mov_imm":
                out += bytes([0xB8 | reg[ins[1]]]) + struct.pack("<I", ins[2])
            elif op == "mov_moffs":
                out += b"\xA3" + struct.pack("<I", ins[1])
            elif op == "ret":
                out += b"\xC3"
            elif op == "call":                      # rel32 computed, not given
                rel = ins[1] - (addr + len(out) + 5)
                out += b"\xE8" + struct.pack("<i", rel)
            elif op == "jl":                        # rel8 computed, not given
                rel = ins[1] - (addr + len(out) + 2)
                assert -128 <= rel <= 127, "jl rel8 out of range"
                out += b"\x7C" + struct.pack("<b", rel)
            elif op == "push":
                out.append(0x50 | reg[ins[1]])
            elif op == "pop":
                out.append(0x58 | reg[ins[1]])
            elif op == "inc":
                out.append(0x40 | reg[ins[1]])
            elif op == "dec":
                out.append(0x48 | reg[ins[1]])
            elif op == "cmp_imm8":
                out += b"\x83" + bytes([0xC0 | (7 << 3) | reg[ins[1]]]) \
                    + struct.pack("<b", ins[2])
            elif op == "mov_rr":
                out += b"\x89" + bytes([0xC0 | (reg[ins[2]] << 3) | reg[ins[1]]])
            elif op == "add_rr":
                out += b"\x01" + bytes([0xC0 | (reg[ins[2]] << 3) | reg[ins[1]]])
            else:
                raise AssertionError(f"bad assembler op {op!r}")
        return out

    code = bytearray()
    code += enc(_start, start_addr)
    assert start_addr + len(code) == fib_addr, hex(start_addr + len(code))
    code += enc(fib, fib_addr)
    assert len(code) == 0x2E, hex(len(code))  # .ret1 lands exactly at +0x2D
    return bytes(code), base_va


def build_pe(code: bytes) -> bytes:
    """Wrap `code` in a minimal PE32 image (test_pe.py header-builder style)."""
    body = bytearray(SEC_RAWSIZE)
    assert len(code) <= SEC_RAWSIZE
    body[0:len(code)] = code

    dos = bytearray(0x40)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 0x40)              # e_lfanew

    coff = struct.pack("<HHIIIHH",
                       0x014C,    # machine i386
                       1,         # one section
                       0,         # timestamp (deterministic)
                       0, 0,      # symbol table
                       224,       # size of optional header (96 + 16*8)
                       0x0102,    # EXECUTABLE_IMAGE | 32BIT_MACHINE
                       )
    dirs = [(0, 0)] * 16                                      # no directories
    optional = bytearray()
    optional += struct.pack("<HBB", 0x010B, 1, 0)             # Magic, linker
    optional += struct.pack("<III", len(code), 0, 0)          # SizeOfCode, ...
    optional += struct.pack("<III", ENTRY_RVA, CODE_RVA, CODE_RVA)
    optional += struct.pack("<II", IMAGE_BASE, SEC_ALIGN)     # Base, SecAlign
    optional += struct.pack("<I", FILE_ALIGN)                 # FileAlign
    optional += struct.pack("<HHHHHH", 4, 0, 0, 0, 4, 0)      # versions
    optional += struct.pack("<I", 0)                          # Win32Version
    optional += struct.pack("<I", SIZE_OF_IMAGE)              # SizeOfImage
    optional += struct.pack("<I", SEC_RAWPTR)                 # SizeOfHeaders
    optional += struct.pack("<IHH", 0, 3, 0)                  # ChkSum, CUI, ..
    optional += struct.pack("<IIII", 0x100000, 0x1000, 0x100000, 0x1000)
    optional += struct.pack("<II", 0, 16)                     # RvaAndSizes=16
    for rva, size in dirs:
        optional += struct.pack("<II", rva, size)
    assert len(optional) == 224, f"optional header is {len(optional)} bytes"

    sect = struct.pack("<8sIIIIIIHHI",
                       b".text", SEC_VSIZE, CODE_RVA, SEC_RAWSIZE, SEC_RAWPTR,
                       0, 0, 0, 0, SEC_CHARS)
    pe = b"PE\x00\x00" + coff + bytes(optional) + sect
    pad = b"\x00" * (SEC_RAWPTR - len(dos) - len(pe))
    assert len(pad) >= 0
    return bytes(dos) + pe + pad + bytes(body)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="build the fib PE32 fixture")
    ap.add_argument("--out", default="build/fib.exe")
    args = ap.parse_args(argv)

    code, _entry = fib_program_bytes(IMAGE_BASE + CODE_RVA,
                                     IMAGE_BASE + RESULT_RVA)
    image = build_pe(code)

    # Cross-check against the M0 bytes: identical program, rebased. The call
    # rel32s and jl rel8 encode identically (pure relative); only byte 1 of
    # the A3 moffs (result slot, offsets 11..14) may differ.
    poc_code, _ = poc_program_bytes()
    diffs = [i for i in range(len(code)) if code[i] != poc_code[i]]
    assert diffs == [12], f"unexpected byte diffs vs lift_poc at {diffs}"

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(image)
    print(f"make_fib_pe: wrote {out} ({len(image)} bytes, "
          f"code {len(code)} bytes @ {IMAGE_BASE + CODE_RVA:#010x}, "
          f"entry {IMAGE_BASE + ENTRY_RVA:#010x}, "
          f"result {IMAGE_BASE + RESULT_RVA:#010x})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
