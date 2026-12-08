#!/usr/bin/env python3
"""fls_family_test.py — census + decode facts behind docs/fleet/FLS_FAMILY.md.

Questions this pins (stdlib-only, read-only, skips cleanly when priv/ is
absent):

  1. CENSUS: does Game.exe import any Fls*-family function (FlsAlloc,
     FlsGetValue, FlsSetValue, FlsFree, msvcrt-era _fls_*)?  Verdict under
     test: NO for both shipped images (1.14b PC, 1.14d).  KERNEL32's whole
     TLS surface is the four Tls* names; no CRT DLL is imported at all, so
     the static CRT's Fls* usage can only ever appear as string literals
     resolved at runtime through GetProcAddress.
  2. DECODE: the cookie 0xfff008e0 stored into TlsAlloc slot 0 in the
     frozen boot rings (docs/fleet/TLS_FIDELITY.md, build/claude-wave4) is
     the synthetic IAT thunk of KERNEL32!TlsGetValue in the booted 1.14b
     image: 0xFFF00000 + 16*142 (pe.py bind order == d2r_pe_load order,
     cross-checked against the shipped loader, see FLS_FAMILY.md).
  3. PROBE BLOCK: the static CRT's FLS/EncodePointer detection strings
     ("KERNEL32.DLL", "FlsAlloc", "FlsGetValue", "FlsSetValue", "FlsFree",
     "EncodePointer") exist in both images -- the exact names the frozen
     ring shows being probed via GetModuleHandleA + GetProcAddress (H3).

Run:  python3 tests/glm_wave2/fls_family_test.py
"""
from __future__ import annotations

import os
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "recomp"))

from pe import PEImage  # noqa: E402

GAME_14B = Path(os.environ.get(
    "D2R_FLS_GAME_14B", str(ROOT / "priv" / "game" / "1.14b" / "PC" / "Game.exe")))
GAME_14D = Path(os.environ.get(
    "D2R_FLS_GAME_14D", str(ROOT / "priv" / "game" / "1.14d" / "Game.exe")))

THUNK_BASE = 0xFFF00000
THUNK_STRIDE = 16
COOKIE = 0xFFF008E0

TLS_NAMES = {"TlsAlloc", "TlsFree", "TlsGetValue", "TlsSetValue"}
FLS_NEEDLES = ("fls",)          # any case-insensitive hit anywhere fails
CRT_DLL_MARKS = ("msvcrt", "msvcr", "ucrtbase", "vcruntime", "crtdll")

# The static-CRT FLS/EncodePointer detection block (VC9/VC10-era): exact
# string order matches the 1.14b image at 0x006F3EBC..0x006F3F0C and the
# 1.14d image at 0x006F290C..0x006F295C (FLS_FAMILY.md).
PROBE_BLOCK = [b"EncodePointer", b"KERNEL32.DLL", b"FlsFree",
               b"FlsSetValue", b"FlsGetValue", b"FlsAlloc"]


def import_names(img: PEImage) -> list[tuple[str, str]]:
    """(dll, name) for every by-name import, in bind order."""
    return [(imp.dll, t) for imp in img.imports() for t in imp.thunks
            if isinstance(t, str)]


def ordinal_dlls(img: PEImage) -> dict[str, int]:
    out: dict[str, int] = {}
    for imp in img.imports():
        n = sum(1 for t in imp.thunks if not isinstance(t, str))
        if n:
            out[imp.dll] = n
    return out


def va_string(img: PEImage, va: int, limit: int = 48) -> str | None:
    off = img.rva_to_offset(va - img.image_base)
    if off is None:
        return None
    return img.data[off:off + limit].split(b"\x00", 1)[0].decode(
        "latin-1", "replace")


def data_fingerprint(img: PEImage) -> tuple[int, ...]:
    """Offsets of the six probe strings inside the raw image (order kept)."""
    return tuple(img.data.find(s + b"\x00") for s in PROBE_BLOCK)


class FlsFamilyBase(unittest.TestCase):
    """Shared assertions, parameterized over one image."""

    image_path: Path

    @classmethod
    def setUpClass(cls):
        if cls is FlsFamilyBase:
            raise unittest.SkipTest("abstract base: parameterize an image")
        cls.img = PEImage.from_file(str(cls.image_path))
        cls.bind = import_names(cls.img)

    def all_thunks(self) -> int:
        return sum(len(imp.thunks) for imp in self.img.imports())

    def test_no_fls_named_import_anywhere(self):
        fls = [(d, n) for d, n in self.bind if "fls" in n.lower()]
        self.assertEqual(fls, [],
                         f"Fls-family imports found (refutes the census): {fls}")

    def test_kernel32_tls_surface_is_exactly_four_tls_names(self):
        k32 = [n for d, n in self.bind if d.lower() == "kernel32.dll"]
        tls = sorted(n for n in k32 if n.lower().startswith("tls"))
        self.assertEqual(tls, sorted(TLS_NAMES))
        self.assertEqual([n for n in k32 if n.lower().startswith("fls")], [])

    def test_no_crt_dll_imported(self):
        dlls = {d.lower() for d, _ in self.bind}
        for mark in CRT_DLL_MARKS:
            self.assertFalse(any(mark in d for d in dlls),
                             f"CRT DLL imported ({mark}) -- would contradict "
                             "the static-CRT-only Fls* conclusion")

    def test_kernel32_has_no_ordinal_thunks(self):
        # Fls* cannot hide behind an unnamed KERNEL32 ordinal import.
        self.assertNotIn("KERNEL32.dll", ordinal_dlls(self.img))

    def test_crt_fls_probe_strings_present(self):
        offs = data_fingerprint(self.img)
        self.assertTrue(all(o >= 0 for o in offs),
                         f"probe strings missing: "
                         f"{list(zip(PROBE_BLOCK, offs))}")
        # All six sit inside one run of the image (the CRT detection block).
        self.assertLess(max(offs) - min(offs), 0x400,
                        "probe strings are not one contiguous CRT block")


@unittest.skipUnless(GAME_14B.exists(),
                     "SKIP: priv/game/1.14b/PC/Game.exe not present "
                     "(priv/ is optional); FLS census + cookie decode "
                     "assertions not run for the frozen-ring image")
class Image14B(FlsFamilyBase):
    """The image the canonical frozen rings booted (report.json --image)."""

    image_path = GAME_14B

    def test_census_shape(self):
        self.assertEqual(self.all_thunks(), 334)

    def test_cookie_is_tlsgetvalue_thunk_142(self):
        # pe.py bind order == d2r_pe_load thunk order (cross-checked against
        # the shipped loader via d2r_pe_thunk_lookup, FLS_FAMILY.md).
        dll, name = self.bind[142]
        self.assertEqual((dll, name), ("KERNEL32.dll", "TlsGetValue"))
        self.assertEqual(THUNK_BASE + THUNK_STRIDE * 142, COOKIE)
        # (the stored value decodes to "address of TlsGetValue" -- the
        # static CRT's bound TLS-getter function pointer, not a cookie)


@unittest.skipUnless(GAME_14D.exists(),
                     "SKIP: priv/game/1.14d/Game.exe not present "
                     "(priv/ is optional); FLS census assertions not run "
                     "for the current target image")
class Image14D(FlsFamilyBase):
    """The current production target image (census must hold here too)."""

    image_path = GAME_14D

    def test_census_shape(self):
        self.assertEqual(self.all_thunks(), 371)

    def test_thunk_142_is_a_different_import_here(self):
        # Same synthetic VA, different meaning per image: in 1.14d slot 142
        # is GetSystemTimeAsFileTime.  Any 0xfff0xxxx decode MUST use the
        # actually booted image (FLS_FAMILY.md honesty note).
        dll, name = self.bind[142]
        self.assertEqual((dll, name), ("KERNEL32.dll",
                                       "GetSystemTimeAsFileTime"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
