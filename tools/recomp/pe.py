#!/usr/bin/env python3
"""pe.py — stdlib-only PE32 (32-bit Windows) parser for d2-recomp.

Purpose in the pipeline: validate and interrogate the user-supplied D2 1.13d
modules (Game.exe, Storm.dll, D2*.dll, ...) before Ghidra analysis: headers,
sections, entry point, import/export tables, and base relocations. This file
deliberately has no third-party dependencies.

Usage:
    python3 pe.py inspect <file.dll|file.exe>

PE32 reference: Microsoft PE Format (MSDN), revision 11.
"""
from __future__ import annotations

import argparse
import struct
import sys
from dataclasses import dataclass

MACHINE_NAMES = {
    0x014C: "i386",
    0x01C0: "ARM",
    0x8664: "x86-64",
    0xAA64: "ARM64",
}
SUBSYSTEM_NAMES = {
    1: "NATIVE",
    2: "WINDOWS_GUI",
    3: "WINDOWS_CUI",
    9: "WINDOWS_CE_GUI",
    16: "WINDOWS_BOOT_APPLICATION",
}
DIRECTORY_NAMES = [
    "export", "import", "resource", "exception", "security", "basereloc",
    "debug", "architecture", "globalptr", "tls", "loadconfig", "boundimport",
    "iat", "delayimport", "complus", "reserved",
]
IMAGE_FILE_MACHINE_I386 = 0x014C
IMAGE_SCN_MEM_DISCARDABLE = 0x02000000
IMAGE_SCN_CNT_UNINITIALIZED_DATA = 0x00000080


class PEError(ValueError):
    """Raised for any malformed or unsupported PE input."""


@dataclass
class Section:
    name: str
    vsize: int
    vaddr: int
    rawsize: int
    rawptr: int
    chars: int

    def contains_rva(self, rva: int) -> bool:
        span = self.vsize if self.vsize else self.rawsize
        return self.vaddr <= rva < self.vaddr + span


@dataclass
class Import:
    dll: str
    thunks: list  # entries are "name" strings or ordinals (int)


@dataclass
class ExportFunction:
    ordinal: int
    rva: int
    name: str | None      # None: exported by ordinal only
    forwarder: str | None  # set when the RVA lands inside the export dir


class PEImage:
    """Minimal read-only PE32 image. Feed it raw file bytes."""

    def __init__(self, data: bytes):
        self.data = data
        self._parse()

    @classmethod
    def from_file(cls, path: str) -> "PEImage":
        with open(path, "rb") as fh:
            return cls(fh.read())

    # -- low-level readers ------------------------------------------------
    def _u8(self, off: int) -> int:
        return self.data[off]

    def _u16(self, off: int) -> int:
        return struct.unpack_from("<H", self.data, off)[0]

    def _u32(self, off: int) -> int:
        return struct.unpack_from("<I", self.data, off)[0]

    # -- header parsing ----------------------------------------------------
    def _parse(self) -> None:
        d = self.data
        if len(d) < 0x40 or d[:2] != b"MZ":
            raise PEError("not a PE file (missing MZ signature)")
        e_lfanew = self._u32(0x3C)
        if e_lfanew + 24 > len(d) or d[e_lfanew:e_lfanew + 4] != b"PE\x00\x00":
            raise PEError("missing PE\\0\\0 signature")

        # COFF file header (20 bytes)
        coff = e_lfanew + 4
        self.machine = self._u16(coff + 0)
        self.nsections = self._u16(coff + 2)
        self.timestamp = self._u32(coff + 4)
        self.size_of_optional = self._u16(coff + 16)
        self.characteristics = self._u16(coff + 18)

        # Optional header, PE32 only (magic 0x10B). D2 1.13d modules are PE32.
        opt = coff + 20
        if self.size_of_optional < 96 or opt + 96 > len(d):
            raise PEError("optional header truncated")
        self.optional_magic = self._u16(opt)
        if self.optional_magic != 0x10B:
            raise PEError(f"unsupported optional header magic 0x{self.optional_magic:04X} "
                          "(only PE32 / 0x10B is supported)")
        self.entry_rva = self._u32(opt + 16)
        self.image_base = self._u32(opt + 28)
        self.section_alignment = self._u32(opt + 32)
        self.file_alignment = self._u32(opt + 36)
        self.subsystem = self._u16(opt + 68)
        self.dll_characteristics = self._u16(opt + 70)
        self.size_of_image = self._u32(opt + 56)
        self.size_of_headers = self._u32(opt + 60)
        n_dirs = self._u32(opt + 92)
        if n_dirs > 16:
            raise PEError(f"unreasonable NumberOfRvaAndSizes {n_dirs}")
        self.data_dirs: list[tuple[int, int]] = []
        dirs_off = opt + 96
        for i in range(n_dirs):
            self.data_dirs.append((self._u32(dirs_off + 8 * i),
                                   self._u32(dirs_off + 8 * i + 4)))

        # Section table
        sect = opt + self.size_of_optional
        end = sect + 40 * self.nsections
        if end > len(d):
            raise PEError("section table truncated")
        self.sections: list[Section] = []
        for i in range(self.nsections):
            o = sect + 40 * i
            name = d[o:o + 8].split(b"\x00", 1)[0].decode("latin-1")
            vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", d, o + 8)
            chars = self._u32(o + 36)
            self.sections.append(Section(name, vsize, vaddr, rawsize, rawptr, chars))

    # -- address translation ------------------------------------------------
    def rva_to_offset(self, rva: int) -> int | None:
        for s in self.sections:
            if s.vaddr <= rva < s.vaddr + s.rawsize:
                return s.rawptr + (rva - s.vaddr)
        # Headers live before the first section.
        if rva < self.size_of_headers:
            return rva
        return None

    def read(self, rva: int, n: int) -> bytes:
        off = self.rva_to_offset(rva)
        if off is None or off + n > len(self.data):
            raise PEError(f"RVA 0x{rva:08X} unmapped or truncated")
        return self.data[off:off + n]

    def _cstr(self, rva: int, limit: int = 4096) -> str:
        """NUL-terminated string at `rva`. The read window clamps to EOF so
        strings near the end of a section parse correctly."""
        off = self.rva_to_offset(rva)
        if off is None:
            raise PEError(f"RVA 0x{rva:08X} unmapped")
        n = min(limit, len(self.data) - off)
        if n <= 0:
            raise PEError(f"RVA 0x{rva:08X} truncated")
        raw = self.data[off:off + n]
        return raw.split(b"\x00", 1)[0].decode("latin-1")

    def _u32_at_rva(self, rva: int) -> int:
        return struct.unpack("<I", self.read(rva, 4))[0]

    def _u16_at_rva(self, rva: int) -> int:
        return struct.unpack("<H", self.read(rva, 2))[0]

    # -- directories ---------------------------------------------------------
    def directory(self, index: int) -> tuple[int, int] | None:
        """Returns (rva, size) or None when the directory is absent."""
        if index >= len(self.data_dirs):
            return None
        rva, size = self.data_dirs[index]
        return (rva, size) if rva else None

    def imports(self) -> list[Import]:
        """Parse the import directory: one Import per DLL, in bind order."""
        dirr = self.directory(1)
        out: list[Import] = []
        if not dirr:
            return out
        rva = dirr[0]
        while True:
            orig, _ts, _fwd, name_rva, first = struct.unpack(
                "<IIIII", self.read(rva, 20))
            if orig == 0 and name_rva == 0 and first == 0:
                break  # terminator descriptor
            dll = self._cstr(name_rva)
            thunk_rva = orig if orig else first
            entries: list[str | int] = []
            while True:
                val = self._u32_at_rva(thunk_rva)
                if val == 0:
                    break
                if val & 0x80000000:
                    entries.append(val & 0xFFFF)  # import by ordinal
                else:
                    entries.append(self._cstr(val + 2))  # skip hint
                thunk_rva += 4
            out.append(Import(dll, entries))
            rva += 20
        return out

    def exports(self) -> list[ExportFunction]:
        """Parse the export directory into flat per-function records."""
        dirr = self.directory(0)
        if not dirr:
            return []
        base_rva, dir_size = dirr
        (_flags, _ts, _maj, _min, _name_rva, ord_base, n_funcs, n_names,
         funcs_rva, names_rva, ords_rva) = struct.unpack(
            "<IIHHIIIIIII", self.read(base_rva, 40))
        funcs = [self._u32_at_rva(funcs_rva + 4 * i) for i in range(n_funcs)]
        names = [self._cstr(self._u32_at_rva(names_rva + 4 * i))
                 for i in range(n_names)]
        ords = [self._u16_at_rva(ords_rva + 2 * i) for i in range(n_names)]
        by_index = {o: names[i] for i, o in enumerate(ords)}
        out: list[ExportFunction] = []
        for i, rva in enumerate(funcs):
            forwarder = None
            if base_rva <= rva < base_rva + max(dir_size, 1):
                forwarder = self._cstr(rva)
            out.append(ExportFunction(ord_base + i, rva,
                                      by_index.get(i), forwarder))
        return out

    def relocations(self) -> list[tuple[int, list[tuple[int, int]]]]:
        """Parse base relocations: list of (page_rva, [(type, offset), ...])."""
        dirr = self.directory(5)
        blocks: list[tuple[int, list[tuple[int, int]]]] = []
        if not dirr:
            return blocks
        rva, total = dirr
        end = rva + total
        while rva < end:
            page, size = struct.unpack("<II", self.read(rva, 8))
            if size == 0:
                break
            entries = []
            for i in range((size - 8) // 2):
                w = self._u16_at_rva(rva + 8 + 2 * i)
                entries.append((w >> 12, w & 0xFFF))
            blocks.append((page, entries))
            rva += size
        return blocks

    # -- reporting ------------------------------------------------------------
    def summary(self) -> str:
        lines = []
        lines.append(f"machine      : {MACHINE_NAMES.get(self.machine, hex(self.machine))}"
                     f" ({self.nsections} sections)")
        lines.append(f"timestamp    : {self.timestamp:#x}")
        lines.append(f"image base   : {self.image_base:#010x}  entry RVA: {self.entry_rva:#010x}")
        lines.append(f"subsystem    : {SUBSYSTEM_NAMES.get(self.subsystem, hex(self.subsystem))}"
                     f"  characteristics: {self.characteristics:#06x}")
        lines.append(f"size of image: {self.size_of_image:#x}")
        lines.append("")
        lines.append("sections:")
        for s in self.sections:
            flags = []
            if s.chars & IMAGE_SCN_CNT_UNINITIALIZED_DATA:
                flags.append("bss")
            if s.chars & IMAGE_SCN_MEM_DISCARDABLE:
                flags.append("discardable")
            lines.append(f"  {s.name:<8} vaddr={s.vaddr:#010x} vsize={s.vsize:#010x}"
                         f" raw={s.rawsize:#010x}@{s.rawptr:#010x} {' '.join(flags)}")
        lines.append("")
        lines.append("data directories:")
        for i, (rva, size) in enumerate(self.data_dirs):
            if rva:
                lines.append(f"  [{i:2d}] {DIRECTORY_NAMES[i]:<12} rva={rva:#010x} size={size:#x}")
        imp = self.imports()
        if imp:
            lines.append("")
            lines.append("imports:")
            for m in imp:
                names = ", ".join(
                    t if isinstance(t, str) else f"ordinal {t}" for t in m.thunks)
                lines.append(f"  {m.dll}: {names}")
        exp = self.exports()
        if exp:
            lines.append("")
            lines.append(f"exports ({len(exp)}):")
            for e in exp[:50]:
                label = e.name or "(ordinal only)"
                extra = f" -> forwarder {e.forwarder}" if e.forwarder else ""
                lines.append(f"  #{e.ordinal} {label} @ rva {e.rva:#010x}{extra}")
            if len(exp) > 50:
                lines.append(f"  ... and {len(exp) - 50} more")
        rel = self.relocations()
        if rel:
            n_entries = sum(len(b[1]) for b in rel)
            lines.append("")
            lines.append(f"base relocations: {len(rel)} blocks, {n_entries} entries")
        return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="stdlib PE32 inspector for d2-recomp")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p_ins = sub.add_parser("inspect", help="print a PE summary")
    p_ins.add_argument("file")
    args = ap.parse_args(argv)
    try:
        img = PEImage.from_file(args.file)
    except (OSError, PEError, struct.error) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(img.summary())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
