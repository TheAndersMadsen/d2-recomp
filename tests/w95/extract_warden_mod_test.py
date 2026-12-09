#!/usr/bin/env python3
"""Unit tests for tools/bnet/extract_warden_mod.py (synthetic `.mod` only)."""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/bnet"))
sys.path.insert(0, str(ROOT / "tools/recomp"))
import extract_warden_mod as ext  # noqa: E402
from pe import PEImage  # noqa: E402


def build_synthetic_mod_blob(key: bytes) -> tuple[bytes, bytes, int]:
    """Construct a minimal synthetic RLE-packed, zlib+SIGN+RC4 `.mod` blob."""
    mapped_sz = 0x3000
    canon = bytearray(mapped_sz)
    # sec0 (.text): rva=0x1000 size=0x100 prot=0x20
    # sec1 (.data): rva=0x2000 size=0x40  prot=0x04
    struct.pack_into("<10I", canon, 0,
                     mapped_sz, 0x1000,
                     0x2800, 2,      # reloc_rva, reloc_cnt
                     0x2020, 1, 1,   # export_rva, export_cnt, export_base
                     0x2030, 1,      # import_rva, import_cnt
                     2)              # sec_count
    struct.pack_into("<III", canon, 40, 0x1000, 0x100, 0x20)
    struct.pack_into("<III", canon, 52, 0x2000, 0x40, 0x04)

    # Code bytes at 0x1000: mov eax, reloc@0x1001 (+0x2010); ret; helper at 0x1010: ret
    canon[0x1000] = 0xB8
    struct.pack_into("<I", canon, 0x1001, 0x2010)
    canon[0x1005] = 0xC3
    canon[0x1010] = 0xC3

    # Export[1] -> 0x1000
    struct.pack_into("<I", canon, 0x2020, 0x1000)
    # Import DLL name + IAT at 0x2050 with non-zero original name hint -> zeroed in canonical sha
    struct.pack_into("<II", canon, 0x2030, 0x2040, 0x2050)
    canon[0x2040:0x204D] = b"KERNEL32.dll\0"
    canon[0x2060:0x206D] = b"GetTickCount\0"
    struct.pack_into("<I", canon, 0x2050, 0x2060)
    struct.pack_into("<I", canon, 0x2054, 0)

    # Reloc table at 0x2800:
    # reloc[0] @ 0x1001 (+0x2010) -> 2B delta
    # reloc[1] @ 0x2010 (+0x1010) -> 4B high-bit (points into executable section -> seed!)
    struct.pack_into("<I", canon, 0x2010, 0x1010)
    canon[0x2800:0x2802] = bytes([0x10, 0x01])
    canon[0x2802:0x2806] = bytes([0x80, 0x00, 0x20, 0x10])

    # RLE encode the body [0x1000..0x3000) in one copy chunk
    body_len = mapped_sz - 0x1000
    raw = (canon[0:40 + 2 * 12]
           + struct.pack("<H", body_len)
           + canon[0x1000:mapped_sz])

    compressed = struct.pack("<I", len(raw)) + zlib.compress(raw) + b"NGIS" + b"\xAB" * 0x100
    enc = ext.rc4_crypt(key, compressed)

    # Compute expected canonical image (FUN_004e0730 copies only 40B header and zeroes IAT)
    expected_canon = bytearray(canon)
    expected_canon[40:40 + 2 * 12] = b"\x00" * (2 * 12)
    struct.pack_into("<I", expected_canon, 0x2050, 0)
    return enc, bytes(expected_canon), mapped_sz


class ExtractWardenModTests(unittest.TestCase):
    def test_synthetic_roundtrip_and_build_dir_guard(self):
        key = bytes(range(16))
        enc, expected_canon, mapped_sz = build_synthetic_mod_blob(key)
        base_build = ROOT / "build"
        base_build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="ext-mod-", dir=base_build) as td:
            td_path = Path(td)
            mod_path = td_path / "synth.mod"
            mod_path.write_bytes(enc)
            out_dir = td_path / "out"
            rc = ext.main([
                "--from-mod", str(mod_path),
                "--key-hex", key.hex(),
                "--canonical-base", "0x12000000",
                "--out", str(out_dir),
            ])
            self.assertEqual(rc, 0)
            canon_out = (out_dir / "canon.bin").read_bytes()
            self.assertEqual(len(canon_out), mapped_sz)
            self.assertEqual(canon_out, expected_canon)

            rel = json.loads((out_dir / "relocs.json").read_text())
            self.assertEqual(rel["canonical_sha256"],
                             hashlib.sha256(expected_canon).hexdigest())
            self.assertEqual(len(rel["relocs"]), 2)
            self.assertEqual(rel["imports"][0]["dll"], "KERNEL32.dll")

            seeds = json.loads((out_dir / "seeds.json").read_text())
            self.assertEqual(seeds, ["0x12001000", "0x12001010"])

            pe = PEImage.from_file(str(out_dir / "module.dll"))
            self.assertEqual(pe.image_base, 0x12000000)
            # Relocated mov eax immediate in .text
            self.assertEqual(struct.unpack_from("<I", pe.read(0x1001, 4))[0],
                             0x12002010)

            with self.assertRaises(ValueError):
                ext.ensure_build_dir(ROOT / "tools/outside")


if __name__ == "__main__":
    unittest.main(verbosity=2)
