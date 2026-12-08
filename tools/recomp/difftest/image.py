"""image.py — the PE image both sides start from, plus the callee stub table.

Sections are laid out at their VAs with their full virtual size (BSS tails
zero-filled). Every IAT slot is patched to a unique sentinel
IMPORT_BASE + 16*i so that `call [iat]` lands on an address the oracle can
recognise and the lifted side sees the identical CALLIND target.

The image is serialized once to build/difftest/image.bin for the C harness:

    "D2DI" u32 nseg  { u32 va, u32 size, u8 data[size] }*

and the stub table to build/difftest/stubs.bin:

    "D2DS" u32 n     { u32 addr, u32 ret_n }*      (sorted by addr)
    "D2DP" u32 m     { u32 addr, u32 ret }*        (pinned stubs, sorted)

ret_n is the immediate of the callee's own `ret imm16` (0 for plain `ret`
and unknown/no-return functions). For imports it is the stdcall argument
bytes from metadata/win32-import-contracts.json (0 for cdecl/unknown), so
the stack after an import stub is the real one: callee bodies executed
natively (bootchain:) return through it with their own `ret`.

The pinned section (run.py --stub ADDR=RET[=NAME]) overrides the seeded
stub triples for specific callee addresses: a call to `addr` returns `ret`
in EAX (ECX = EDX = 0) on BOTH sides — emu.py and harness.c — so a
non-leaf body is verified modulo its stubbed callees.
"""
from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from pe import PEImage                                     # noqa: E402
from paths import destination                              # noqa: E402
from state import IMPORT_BASE, PAGE                        # noqa: E402


def _align_up(v: int, a: int) -> int:
    return (v + a - 1) & ~(a - 1)


CONTRACTS = HERE.parents[2] / "metadata" / "win32-import-contracts.json"


def import_cleanup(path: Path = CONTRACTS) -> dict[tuple[str, str], int]:
    """(dll lower-case, symbol) -> stack bytes a stdcall import pops."""
    try:
        doc = json.loads(Path(path).read_text())
    except (OSError, ValueError):
        return {}
    out = {}
    for c in doc.get("contracts", []):
        if (c.get("calling_convention") == "stdcall"
                and isinstance(c.get("stack_bytes"), int)):
            sym = (c["symbol"] if "symbol" in c
                   else f"Ordinal_{c.get('ordinal')}")   # meta.json naming
            out[(c["dll"].lower(), sym)] = c["stack_bytes"]
    return out


class Image:
    def __init__(self, pe_path: str, meta: dict, index: dict):
        pe = PEImage.from_file(pe_path)
        self.base = pe.image_base
        self.segments: list[tuple[int, bytearray]] = []
        hdr = _align_up(max(pe.size_of_headers, 1), PAGE)
        self.segments.append((self.base, bytearray(pe.data[:hdr].ljust(hdr, b"\0"))))
        for s in sorted(pe.sections, key=lambda s: s.vaddr):
            vsize = _align_up(max(s.vsize, s.rawsize), PAGE)
            raw = pe.data[s.rawptr:s.rawptr + min(s.rawsize, vsize)]
            self.segments.append((self.base + s.vaddr,
                                  bytearray(raw.ljust(vsize, b"\0"))))
        self.data_lo, self.data_hi = self._section_range(pe, ".data")
        self.imports: dict[int, str] = {}
        for i, imp in enumerate(sorted(meta.get("imports", []),
                                       key=lambda m: m["iat"] or 0)):
            if not imp.get("iat"):
                continue
            sentinel = IMPORT_BASE + 16 * i
            self.write(imp["iat"], struct.pack("<I", sentinel))
            self.imports[sentinel] = f"{imp['library']}!{imp['name']}"
        self.ret_n: dict[int, int] = {}
        cleanup = import_cleanup()
        for sentinel, name in self.imports.items():
            dll, sym = name.split("!", 1)
            n = cleanup.get((dll.lower(), sym))
            if n:
                self.ret_n[sentinel] = n
        for k, rec in index["functions"].items():
            if rec.get("ret_n"):
                self.ret_n[int(k)] = rec["ret_n"]

    def _section_range(self, pe: PEImage, name: str) -> tuple[int, int]:
        for s in pe.sections:
            if s.name.rstrip("\0") == name:
                return (self.base + s.vaddr,
                        self.base + s.vaddr + max(s.vsize, s.rawsize))
        return self.base, self.base + PAGE

    def find(self, va: int) -> tuple[int, bytearray] | None:
        for base, data in self.segments:
            if base <= va < base + len(data):
                return base, data
        return None

    def write(self, va: int, blob: bytes) -> None:
        hit = self.find(va)
        if hit is None:
            raise ValueError(f"image write outside sections: {va:#x}")
        base, data = hit
        data[va - base:va - base + len(blob)] = blob

    def read(self, va: int, n: int) -> bytes:
        hit = self.find(va)
        if hit is None:
            return b""
        base, data = hit
        return bytes(data[va - base:va - base + n])

    def dump(self, image_bin: str, stubs_bin: str,
             pins: list[tuple[int, int]] | None = None) -> None:
        pins = sorted(pins or [])
        seen = set()
        for addr, ret in pins:
            if not (0 <= addr <= 0xFFFFFFFF and 0 <= ret <= 0xFFFFFFFF):
                raise ValueError("stub address and return must be unsigned 32-bit")
            if addr in seen:
                raise ValueError(f"stub {addr:#010x} pinned twice")
            seen.add(addr)
        image_bin, stubs_bin = destination(image_bin), destination(stubs_bin)
        with open(image_bin, "wb") as fh:
            fh.write(b"D2DI" + struct.pack("<I", len(self.segments)))
            for va, data in self.segments:
                fh.write(struct.pack("<II", va, len(data)))
                fh.write(data)
        with open(stubs_bin, "wb") as fh:
            items = sorted(self.ret_n.items())
            fh.write(b"D2DS" + struct.pack("<I", len(items)))
            for a, n in items:
                fh.write(struct.pack("<II", a, n))
            fh.write(b"D2DP" + struct.pack("<I", len(pins)))
            for a, r in pins:
                fh.write(struct.pack("<II", a, r))
