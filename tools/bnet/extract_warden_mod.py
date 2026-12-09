#!/usr/bin/env python3
"""extract_warden_mod.py — extract Blizzard `.mod` Warden modules cleanly.

Unpacks either the embedded Maiev bootstrap module inside a retail 1.14d
Game.exe or an external RC4-encrypted `.mod` blob + 16-byte key, verifies the
MD5 (for Game.exe) and RSA/SIGN trailer framing, reconstructs the canonical
base-0 image, emits:
  * module.dll  — PE32 image mapped at canonical_base (default 0x12000000)
  * canon.bin   — canonical un-relocated mapped image (for Unicorn proof)
  * relocs.json — canonical_base, mapped_size, canonical_sha256, relocs[]
  * seeds.json  — executable function-entry seeds (exports + code relocs)

All outputs must resolve inside `<repo>/build/` (zero Blizzard bytes in git).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# Game.exe 1.14d embedded Maiev bootstrap module constants (FUN_0047fee0)
MAIEV_BLOB_VA = 0x006D74B0
MAIEV_BLOB_SIZE = 0x12B2
MAIEV_MD5_VA = 0x006D8768
MAIEV_KEY_VA = 0x006D8778
FILE_ALIGN = 0x200
SEC_ALIGN = 0x1000


def ensure_build_dir(path: Path) -> Path:
    resolved = path.resolve()
    if not resolved.is_relative_to((ROOT / "build").resolve()):
        raise ValueError(
            f"refusing output outside ignored build/: {path} -> {resolved}")
    return resolved


def rc4_crypt(key: bytes, data: bytes) -> bytes:
    S = list(range(256))
    j = 0
    klen = len(key)
    for i in range(256):
        j = (j + key[i % klen] + S[i]) & 0xFF
        S[i], S[j] = S[j], S[i]
    out = bytearray(len(data))
    i = j = 0
    for k, b in enumerate(data):
        i = (i + 1) & 0xFF
        j = (j + S[i]) & 0xFF
        S[i], S[j] = S[j], S[i]
        out[k] = b ^ S[(S[i] + S[j]) & 0xFF]
    return bytes(out)


def va_to_pe_offset(data: bytes, va: int) -> int:
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    nsect = struct.unpack_from("<H", data, pe_off + 6)[0]
    opt_sz = struct.unpack_from("<H", data, pe_off + 20)[0]
    img_base = struct.unpack_from("<I", data, pe_off + 24 + 28)[0]
    sect_off = pe_off + 24 + opt_sz
    rva = va - img_base
    for i in range(nsect):
        s = sect_off + i * 40
        vsz, vaddr, rsz, rptr = struct.unpack_from("<IIII", data, s + 8)
        if vaddr <= rva < vaddr + max(vsz, rsz):
            return rptr + (rva - vaddr)
    raise ValueError(f"VA {va:#010x} not mapped in PE")


def decompress_mod_blob(enc: bytes, key: bytes) -> bytes:
    if len(enc) <= 0x108:
        raise ValueError(f"encrypted .mod too short: {len(enc)} bytes")
    dec = rc4_crypt(key, enc)
    sign_pos = len(dec) - 0x104
    magic = dec[sign_pos:sign_pos + 4]
    if magic != b"NGIS":
        raise ValueError(f"unexpected .mod signature tag {magic!r} (want b'NGIS')")
    uncomp_sz = struct.unpack_from("<I", dec, 0)[0]
    raw = zlib.decompress(dec[4:sign_pos])
    if len(raw) != uncomp_sz:
        raise ValueError(
            f"decompressed length {len(raw)} != header length {uncomp_sz}")
    return raw


def _cstr(buf: bytes, off: int) -> str:
    end = buf.index(0, off)
    return buf[off:end].decode("ascii", "replace")


def unpack_mod_image(raw: bytes) -> dict:
    if len(raw) < 40:
        raise ValueError("uncompressed .mod shorter than 40-byte header")
    hdr = struct.unpack_from("<10I", raw, 0)
    (mapped_sz, _entry_word, reloc_rva, reloc_cnt, export_rva, export_cnt,
     export_base, import_rva, import_cnt, n_sec) = hdr
    if mapped_sz < 40 or n_sec == 0 or 40 + n_sec * 12 > len(raw):
        raise ValueError(f"invalid .mod header: mapped={mapped_sz:#x} n_sec={n_sec}")

    secs = []
    for si in range(n_sec):
        rva, sz, prot = struct.unpack_from("<III", raw, 40 + si * 12)
        secs.append({"rva": rva, "size": sz, "prot": prot})

    img = bytearray(mapped_sz)
    img[0:40] = raw[0:40]
    dst = secs[0]["rva"]
    src = 40 + n_sec * 12
    copy_mode = True
    while dst < mapped_sz:
        if src + 2 > len(raw):
            raise ValueError("truncated RLE span length")
        ln = struct.unpack_from("<H", raw, src)[0]
        src += 2
        if dst + ln > mapped_sz:
            raise ValueError(f"RLE span {dst:#x}+{ln:#x} exceeds mapped_size {mapped_sz:#x}")
        if copy_mode:
            if src + ln > len(raw):
                raise ValueError("truncated RLE copy bytes")
            img[dst:dst + ln] = raw[src:src + ln]
            src += ln
        dst += ln
        if dst >= mapped_sz:
            break
        copy_mode = not copy_mode

    # Parse base relocations
    relocs = []
    rva = 0
    p = reloc_rva
    for _ in range(reloc_cnt):
        b = img[p]
        if b & 0x80:
            rva = (((b & 0x7F) << 24) | (img[p + 1] << 16)
                   | (img[p + 2] << 8) | img[p + 3])
            p += 4
        else:
            rva += (b << 8) | img[p + 1]
            p += 2
        target_rva = struct.unpack_from("<I", img, rva)[0]
        relocs.append({"rva": rva, "target_rva": target_rva})

    # Parse exports
    exports = []
    for ei in range(export_cnt):
        exp_rva = struct.unpack_from("<I", img, export_rva + ei * 4)[0]
        exports.append({"ordinal": export_base + ei, "rva": exp_rva})

    # Parse imports and compute canonical hash with IAT slots zeroed
    canon = bytearray(img)
    imports = []
    for ii in range(import_cnt):
        dll_rva, iat_rva = struct.unpack_from("<II", img, import_rva + ii * 8)
        dll_name = _cstr(img, dll_rva)
        funcs = []
        ip = iat_rva
        while ip <= mapped_sz - 4:
            val = struct.unpack_from("<I", img, ip)[0]
            if val == 0:
                break
            if val & 0x80000000:
                funcs.append({"iat_rva": ip, "ordinal": val & 0x7FFFFFFF})
            else:
                funcs.append({"iat_rva": ip, "name": _cstr(img, val)})
            struct.pack_into("<I", canon, ip, 0)
            ip += 4
        imports.append({"dll": dll_name, "iat_rva": iat_rva, "entries": funcs})

    canon_bytes = bytes(canon)
    canon_sha256 = hashlib.sha256(canon_bytes).hexdigest()

    return {
        "mapped_size": mapped_sz,
        "sections": secs,
        "relocs": relocs,
        "exports": exports,
        "imports": imports,
        "canon": canon_bytes,
        "canonical_sha256": canon_sha256,
    }


def _pe_chars_from_prot(prot: int) -> tuple[str, int]:
    # Win32 PAGE_* -> PE section name + Characteristics
    if prot & 0xF0:
        write_bit = 0x80000000 if (prot & 0xC0) else 0
        return ".text", 0x60000020 | write_bit
    if prot == 0x02:
        return ".rdata", 0x40000040
    return ".data", 0xC0000040


def build_pe_dll(canon: bytes, secs: list[dict], relocs: list[dict],
                 exports: list[dict], canonical_base: int) -> bytes:
    img = bytearray(canon)
    for r in relocs:
        off = r["rva"]
        struct.pack_into("<I", img, off, (r["target_rva"] + canonical_base) & 0xFFFFFFFF)

    nsect = len(secs)
    raw_hdr_sz = 0x40 + 4 + 20 + 224 + nsect * 40
    size_of_headers = ((raw_hdr_sz + FILE_ALIGN - 1) // FILE_ALIGN) * FILE_ALIGN

    sec_blobs = []
    sec_headers = []
    file_cursor = size_of_headers
    max_va_end = 0
    for idx, s in enumerate(secs):
        srva, ssz, prot = s["rva"], s["size"], s["prot"]
        raw_sz = ((max(ssz, 1) + FILE_ALIGN - 1) // FILE_ALIGN) * FILE_ALIGN
        blob = bytes(img[srva:srva + ssz]).ljust(raw_sz, b"\x00")
        name_str, chars = _pe_chars_from_prot(prot)
        if idx > 0 and name_str == ".text":
            name_str = f".code{idx}"
        sec_blobs.append(blob)
        sec_headers.append((name_str.encode("ascii")[:8].ljust(8, b"\x00"),
                            max(ssz, 1), srva, raw_sz, file_cursor, chars))
        file_cursor += raw_sz
        max_va_end = max(max_va_end, ((srva + max(ssz, 1) + SEC_ALIGN - 1) // SEC_ALIGN) * SEC_ALIGN)

    total_len = file_cursor
    out = bytearray(total_len)
    out[0:2] = b"MZ"
    struct.pack_into("<I", out, 0x3C, 0x40)
    out[0x40:0x44] = b"PE\0\0"
    coff = 0x44
    opt = coff + 20
    sect = opt + 224
    # PE32 DLL headers
    struct.pack_into("<HHIIIHH", out, coff, 0x014C, nsect, 0, 0, 0, 224, 0x2102)
    entry_rva = exports[0]["rva"] if exports else secs[0]["rva"]
    struct.pack_into("<HBBIIIIII", out, opt,
                     0x010B, 6, 0, 0, 0, 0, entry_rva, secs[0]["rva"], 0)
    struct.pack_into("<IIIHHHHHHIIIIHHIIIIII", out, opt + 28,
                     canonical_base, SEC_ALIGN, FILE_ALIGN,
                     4, 0, 0, 0, 4, 0, 0,
                     max(max_va_end, len(canon)), size_of_headers, 0, 3, 0,
                     0x100000, 0x1000, 0x100000, 0x1000, 0, 16)

    for i, (nm, vsz, vrva, rsz, rptr, chars) in enumerate(sec_headers):
        struct.pack_into("<8sIIIIIIHHI", out, sect + i * 40,
                         nm, vsz, vrva, rsz, rptr, 0, 0, 0, 0, chars)
        out[rptr:rptr + rsz] = sec_blobs[i]

    return bytes(out)


def compute_seeds(info: dict, canonical_base: int) -> list[str]:
    exec_ranges = [
        (s["rva"], s["rva"] + s["size"])
        for s in info["sections"]
        if (s["prot"] & 0xF0) != 0
    ]
    seeds = {canonical_base + e["rva"] for e in info["exports"]}
    for r in info["relocs"]:
        trva = r["target_rva"]
        if any(lo <= trva < hi for lo, hi in exec_ranges):
            seeds.add(canonical_base + trva)
    return [f"{va:#010x}" for va in sorted(seeds)]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--from-game-exe", type=Path, help="path to Game.exe (1.14d)")
    src.add_argument("--from-mod", type=Path, help="path to raw encrypted .mod blob")
    ap.add_argument("--key-hex", help="32-hex RC4 key (required with --from-mod)")
    ap.add_argument("--canonical-base", type=lambda v: int(v, 0), default=0x12000000,
                    help="canonical PE ImageBase for lifting (default: 0x12000000)")
    ap.add_argument("--out", type=Path, required=True, help="output dir inside build/")
    args = ap.parse_args(argv)

    outdir = ensure_build_dir(args.out)
    if args.from_game_exe:
        exe = args.from_game_exe.read_bytes()
        blob_off = va_to_pe_offset(exe, MAIEV_BLOB_VA)
        md5_off = va_to_pe_offset(exe, MAIEV_MD5_VA)
        key_off = va_to_pe_offset(exe, MAIEV_KEY_VA)
        enc = exe[blob_off:blob_off + MAIEV_BLOB_SIZE]
        md5_ref = exe[md5_off:md5_off + 16]
        key = exe[key_off:key_off + 16]
        if hashlib.md5(enc).digest() != md5_ref:
            raise ValueError("Game.exe embedded Maiev blob MD5 mismatch")
    else:
        if not args.key_hex or len(args.key_hex) != 32:
            raise ValueError("--key-hex (32 hex chars) is required with --from-mod")
        enc = args.from_mod.read_bytes()
        key = bytes.fromhex(args.key_hex)

    raw = decompress_mod_blob(enc, key)
    info = unpack_mod_image(raw)
    dll_bytes = build_pe_dll(info["canon"], info["sections"], info["relocs"],
                             info["exports"], args.canonical_base)
    seeds = compute_seeds(info, args.canonical_base)

    outdir.mkdir(parents=True, exist_ok=True)
    (outdir / "canon.bin").write_bytes(info["canon"])
    (outdir / "module.dll").write_bytes(dll_bytes)
    (outdir / "seeds.json").write_text(json.dumps(seeds, indent=2) + "\n", encoding="utf-8")
    (outdir / "relocs.json").write_text(json.dumps({
        "canonical_base": args.canonical_base,
        "mapped_size": info["mapped_size"],
        "canonical_sha256": info["canonical_sha256"],
        "sections": info["sections"],
        "exports": info["exports"],
        "imports": info["imports"],
        "relocs": info["relocs"],
    }, indent=2) + "\n", encoding="utf-8")

    print(f"extracted: mapped_size={info['mapped_size']:#x} "
          f"canonical_sha256={info['canonical_sha256']} "
          f"relocs={len(info['relocs'])} exports={len(info['exports'])} "
          f"imports={len(info['imports'])} seeds={len(seeds)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
