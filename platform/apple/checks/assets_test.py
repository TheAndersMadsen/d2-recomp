#!/usr/bin/env python3
"""Synthetic archive import, replacement, manifest and sandbox boundary checks."""
from pathlib import Path
import concurrent.futures
import os
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
from mpq import build_mpq  # noqa: E402


def main():
    executable, parent = sys.argv[1:]
    Path(parent).mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="run-", dir=parent) as tmp:
        base = Path(tmp)
        source, root = base / "source", base / "GameData"
        source.mkdir()
        root.mkdir()

        def run(*args, ok=True):
            p = subprocess.run([executable, *map(str, args)], capture_output=True, text=True, timeout=15)
            assert p.returncode == (0 if ok else 1), (args, p.returncode, p.stdout, p.stderr)
            return p

        archive = build_mpq([("authored.txt", b"Apple import synthetic fixture")])
        names = ["d2data.mpq", "d2char.mpq", "d2exp.mpq", "d2sfx.mpq", "d2speech.mpq",
                 "d2music.mpq", "d2xmusic.mpq", "d2xtalk.mpq", "patch_d2.mpq"]
        for name in names:
            path = source / name.upper()
            path.write_bytes(archive)
            run("import", path, root)
            assert (root / name).read_bytes() == archive
        pe = bytearray(128)
        pe[:2] = b"MZ"
        struct.pack_into("<I", pe, 60, 64)
        pe[64:68] = b"PE\0\0"
        struct.pack_into("<H", pe, 68, 0x14c)
        struct.pack_into("<H", pe, 88, 0x10b)
        # D2.LNG is the PE32 resource datafile the guest maps at boot
        # (LoadLibraryExA ... DATAFILE); the same structural check applies.
        (source / "D2.LNG").write_bytes(pe)
        run("import", source / "D2.LNG", root)
        assert (root / "D2.LNG").read_bytes() == pe
        report = run("scan", root, ok=False)
        assert "Game.exe" in report.stderr
        (source / "Game.exe").write_bytes(pe)
        run("import", source / "Game.exe", root)
        run("scan", root)
        # Invalid replacements must preserve the previously imported bytes.
        (source / "D2DATA.MPQ").write_bytes(b"truncated")
        run("import", source / "D2DATA.MPQ", root, ok=False)
        assert (root / "d2data.mpq").read_bytes() == archive
        (source / "D2.LNG").write_bytes(b"not a pe image")
        run("import", source / "D2.LNG", root, ok=False)
        assert (root / "D2.LNG").read_bytes() == pe
        classic_patch = build_mpq([
            ("data\\global\\chars\\AI\\HD\\AIHDBHMNUHTH.dcc",
             b"\x74\x06\x01" + b"\x00" * 20),
        ])
        (source / "PATCH_D2.MPQ").write_bytes(classic_patch)
        rej = run("import", source / "PATCH_D2.MPQ", root, ok=False)
        assert "LoD patch_d2.mpq" in rej.stderr, rej.stderr
        assert (root / "patch_d2.mpq").read_bytes() == archive
        (source / "unknown.mpq").write_bytes(archive)
        run("import", source / "unknown.mpq", root, ok=False)
        (source / "D2DATA.MPQ").unlink()
        (source / "D2DATA.MPQ").symlink_to(source / "unknown.mpq")
        run("import", source / "D2DATA.MPQ", root, ok=False)
        (source / "D2DATA.MPQ").unlink()
        os.mkfifo(source / "D2DATA.MPQ")
        run("import", source / "D2DATA.MPQ", root, ok=False)
        (source / "D2DATA.MPQ").unlink()
        (source / "D2DATA.MPQ").write_bytes(archive)
        (root / "d2data.mpq").unlink()
        (root / "d2data.mpq").symlink_to(source / "unknown.mpq")
        run("import", source / "D2DATA.MPQ", root, ok=False)
        (root / "d2data.mpq").unlink()
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(lambda _: run("import", source / "D2DATA.MPQ", root), range(2)))
        run("scan", root)
        assert not list(root.glob(".import-*"))
        (root / "d2xvideo.mpq").write_bytes(b"invalid optional movie archive")
        assert "d2xvideo.mpq" in run("scan", root, ok=False).stderr
    print("apple assets: PASS (manifest, case normalization, validated atomic copy, preserved replacement, links/FIFO, concurrency, PE32 D2.LNG)")


if __name__ == "__main__":
    main()
