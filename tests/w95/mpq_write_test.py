#!/usr/bin/env python3
"""tests/w95/mpq_write_test.py — unit tests for tools/mpq_write.py (wave 95, lane w95-keympq).

Synthetic archives only (built with tools/mpq.py's build_mpq or
mpq_write.create_archive); no game data required:

  * adding named files (sectored and raw encodings, single and multi-sector)
    to synthetic MPQ v1 archives at header offsets 0 and 0x200;
  * existing blocks stay byte-identical and at the same offset; tables
    relocate after the added blocks, preserving table order;
  * strip() is the exact byte-identical inverse, and refuses without writing
    when the archive has been modified;
  * hash table linear probing on collisions, DELETED slot reuse and exact
    restoration, and full-table refusal;
  * standard MPQ encryption vectors (file_key and sector/table encryption);
  * both readers (Python tools/mpq.py and native C runtime/src/mpq.c via
    tests/w95/mpq_write_reader.c) read every added and pre-existing file
    with matching SHA-256;
  * CLI refusal paths (symlinks, duplicates, internal names, <4 bytes, v2).

Run:  python3 -m unittest -v tests/w95/mpq_write_test.py
"""

from __future__ import annotations

import hashlib
import io
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "tools"))
sys.path.insert(0, str(REPO_ROOT / "tools" / "bnet"))

import cdkey  # noqa: E402
import mpq  # noqa: E402
import mpq_write as W  # noqa: E402


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _read_all_mpq(path: Path) -> dict[str, bytes]:
    with open(path, "rb") as fh:
        a = mpq.MpqArchive(fh, str(path))
    out = {}
    for _idx, name in a.names.items():
        out[name] = a.read(name)
    return out


class MpqWriteCoreTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="d2r-mpq-write-test-")
        self.base = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def _make_base(self, name: str = "base.mpq", header_at: int = 0) -> Path:
        p = self.base / name
        # 4 files + (listfile) = 5 entries -> build_mpq allocates 8 hash slots (3 free)
        files = [
            ("data\\existing\\hello.txt", b"hello world from existing archive\n"),
            ("data\\existing\\bin.dat", bytes((i * 29) & 0xFF for i in range(6000))),
            ("data\\existing\\pad1.bin", b"pad1-content"),
            ("data\\existing\\pad2.bin", b"pad2-content"),
        ]
        p.write_bytes(mpq.build_mpq(files, version=1, header_at=header_at))
        return p

    def test_file_key_vector(self):
        # Standard Storm key adjustment: ((HashString(basename, 3) + offset) ^ fsize) & U32
        name = "data\\global\\sfx\\cursor\\wavindx.wav"
        base_hash = mpq.hash_string("wavindx.wav", mpq.HASH_FILE_KEY)
        self.assertEqual(W.file_key(name, 0x1000, 72), ((base_hash + 0x1000) ^ 72) & W.U32)
        # Case-insensitive basename
        self.assertEqual(W.file_key(name.upper(), 0x1000, 72), W.file_key(name, 0x1000, 72))

    def test_add_and_strip_round_trip_both_encodings_and_offsets(self):
        for header_at in (0, 0x200):
            for encoding in (W.SECTORED, W.RAW):
                arc = self._make_base(f"t_{header_at}_{encoding}.mpq", header_at=header_at)
                orig_bytes = arc.read_bytes()
                orig_sha = _sha256(orig_bytes)
                with open(arc, "rb") as fh:
                    h0 = W.read_header(fh)
                    _, bw0 = W.load_tables(fh, h0)
                old_tables_start = min(h0.hash_pos, h0.block_pos)

                key_payload = cdkey.encode(cdkey.payload_for("X82294NK8BCFG8FN"))
                owner_payload = cdkey.encode(cdkey.payload_for("Synthetic Owner"))
                multi_sector = bytes((i * 73 + 11) & 0xFF for i in range(9500))
                additions = [
                    (cdkey.CLASSIC_FALLBACK, key_payload),
                    (cdkey.OWNER_FALLBACK, owner_payload),
                    ("data\\global\\multi\\big.bin", multi_sector),
                ]
                rec = W.add_files(str(arc), additions, encoding=encoding)

                # Every byte before the old first table (except the 0x20-byte header) is untouched.
                new_bytes = arc.read_bytes()
                self.assertEqual(new_bytes[:header_at], orig_bytes[:header_at])
                self.assertEqual(
                    new_bytes[header_at + W.HEADER_SIZE:header_at + old_tables_start],
                    orig_bytes[header_at + W.HEADER_SIZE:header_at + old_tables_start],
                )

                # Tables relocated after added blocks; header updated.
                with open(arc, "rb") as fh:
                    h1 = W.read_header(fh)
                    _, bw1 = W.load_tables(fh, h1)
                self.assertEqual(h1.block_count, h0.block_count + len(additions))
                self.assertEqual(bw1[:len(bw0)], bw0)
                self.assertGreater(min(h1.hash_pos, h1.block_pos), old_tables_start)

                # Python reader reads added files AND pre-existing files.
                a = W.check_with_reader(str(arc), rec, dict(additions))
                self.assertEqual(a.read("data\\existing\\hello.txt"),
                                 b"hello world from existing archive\n")
                self.assertEqual(a.read("data\\existing\\bin.dat"),
                                 bytes((i * 29) & 0xFF for i in range(6000)))
                self.assertEqual(
                    cdkey.decode(a.read(cdkey.CLASSIC_FALLBACK)),
                    cdkey.payload_for("X82294NK8BCFG8FN"),
                )

                # strip() is the exact byte-identical inverse.
                self.assertEqual(W.stripped_sha256(str(arc), rec), orig_sha)
                W.strip(str(arc), rec)
                self.assertEqual(arc.read_bytes(), orig_bytes)
                self.assertEqual(_sha256(arc.read_bytes()), orig_sha)

    def test_preserves_block_before_hash_table_order(self):
        # Construct an archive whose block table precedes its hash table.
        arc = self._make_base("order.mpq", header_at=0)
        with open(arc, "r+b") as fh:
            h0 = W.read_header(fh)
            hw, bw = W.load_tables(fh, h0)
            start = min(h0.hash_pos, h0.block_pos)
            b_blob = mpq.encrypt_words(bw, W.BLOCK_KEY)
            h_blob = mpq.encrypt_words(hw, W.HASH_KEY)
            new_bpos = start
            new_hpos = start + len(b_blob)
            fh.seek(start)
            fh.write(b_blob + h_blob)
            fh.seek(0)
            fh.write(h0.pack(new_hpos, new_bpos, new_hpos + len(h_blob), h0.block_count))
        orig = arc.read_bytes()
        rec = W.add_files(str(arc), [("data\\added.bin", b"0123456789abcdef")])
        with open(arc, "rb") as fh:
            h1 = W.read_header(fh)
        self.assertLess(h1.block_pos, h1.hash_pos)
        W.check_with_reader(str(arc), rec, {"data\\added.bin": b"0123456789abcdef"})
        W.strip(str(arc), rec)
        self.assertEqual(arc.read_bytes(), orig)

    def test_hash_collisions_and_deleted_slot_reuse(self):
        # Build a tiny 4-slot archive with 1 existing file so collisions are guaranteed.
        arc = self.base / "tiny.mpq"
        W.create_archive(str(arc), [("seed.bin", b"seed-data-0123")])
        with open(arc, "rb") as fh:
            h0 = W.read_header(fh)
        self.assertEqual(h0.hash_count, 4)

        # Find two names that hash to the exact same initial slot mod 4.
        by_slot: dict[int, list[str]] = {}
        for i in range(200):
            cand = f"dir\\f{i}.dat"
            slot = mpq.hash_string(cand, mpq.HASH_TABLE_OFFSET) & (h0.hash_count - 1)
            by_slot.setdefault(slot, []).append(cand)
        colliding = next(v[:3] for v in by_slot.values() if len(v) >= 3)

        orig = arc.read_bytes()
        pairs = [(n, f"payload-for-{n}".encode("ascii")) for n in colliding]
        rec = W.add_files(str(arc), pairs)
        W.check_with_reader(str(arc), rec, dict(pairs))
        # Now all 4 slots are full -> adding one more must refuse before writing.
        before_full = arc.read_bytes()
        with self.assertRaisesRegex(W.MpqWriteError, "no free slot"):
            W.add_files(str(arc), [("overflow.bin", b"12345678")])
        self.assertEqual(arc.read_bytes(), before_full)

        # Strip restores exact original.
        W.strip(str(arc), rec)
        self.assertEqual(arc.read_bytes(), orig)

        # Mark one free slot as DELETED (0xFFFFFFFE) and verify reuse + exact restore.
        target_name = colliding[0]
        target_slot = mpq.hash_string(target_name, mpq.HASH_TABLE_OFFSET) & (h0.hash_count - 1)
        with open(arc, "r+b") as fh:
            hw, bw = W.load_tables(fh, h0)
            if hw[target_slot * 4 + 3] != W.FREE:
                target_slot = (target_slot + 1) & (h0.hash_count - 1)
            hw[target_slot * 4:target_slot * 4 + 4] = [0x11111111, 0x22222222, 0, W.DELETED]
            fh.seek(h0.hash_pos)
            fh.write(mpq.encrypt_words(hw, W.HASH_KEY))
        orig_deleted = arc.read_bytes()
        rec2 = W.add_files(str(arc), [(target_name, b"reused-deleted-slot")])
        W.check_with_reader(str(arc), rec2, {target_name: b"reused-deleted-slot"})
        W.strip(str(arc), rec2)
        self.assertEqual(arc.read_bytes(), orig_deleted)

    def test_refusals_write_nothing(self):
        arc = self._make_base("refuse.mpq")
        orig = arc.read_bytes()
        for bad_files in (
            [],
            [("data\\existing\\hello.txt", b"duplicate")],
            [("(listfile)", b"internal")],
            [("(attributes)", b"internal")],
            [("(signature)", b"internal")],
            [("tiny.bin", b"")],
            [("tiny.bin", b"123")],
            [("a.bin", b"1234"), ("A.BIN", b"5678")],
            [("bad\\..\\rel.bin", b"1234")],
        ):
            with self.assertRaises(W.MpqWriteError, msg=repr(bad_files)):
                W.add_files(str(arc), bad_files)
            self.assertEqual(arc.read_bytes(), orig)

        # v2 archive refused
        v2 = self.base / "v2.mpq"
        v2.write_bytes(mpq.build_mpq([("a.bin", b"12345678")], version=2, header_at=0))
        with self.assertRaisesRegex(W.MpqWriteError, "v1"):
            W.add_files(str(v2), [("b.bin", b"12345678")])

        # Trailing bytes after tables refused
        tr = self._make_base("trailing.mpq")
        tr.write_bytes(tr.read_bytes() + b"extra")
        with self.assertRaisesRegex(W.MpqWriteError, "last bytes"):
            W.add_files(str(tr), [("b.bin", b"12345678")])

    def test_strip_refuses_tampered_archive(self):
        arc = self._make_base("tamper.mpq")
        rec = W.add_files(str(arc), [("data\\k.bin", b"payload-12345678")])
        # Flip one byte inside existing data block -> SHA-256 mismatch on strip
        data = bytearray(arc.read_bytes())
        data[W.HEADER_SIZE + 2] ^= 0xFF
        arc.write_bytes(bytes(data))
        tampered = arc.read_bytes()
        with self.assertRaisesRegex(W.MpqWriteError, "SHA-256"):
            W.strip(str(arc), rec)
        self.assertEqual(arc.read_bytes(), tampered)

    def test_cli_refuses_symlink_and_roundtrips(self):
        arc = self._make_base("cli.mpq")
        orig = arc.read_bytes()
        link = self.base / "link.mpq"
        os.symlink(arc, link)
        payload = self.base / "payload.bin"
        payload.write_bytes(b"cli-payload-01234567")
        receipt = self.base / "rec.json"

        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            rc = W.main(["add", str(link), "--receipt", str(receipt),
                         f"data\\cli.bin={payload}"])
        self.assertEqual(rc, 1)
        self.assertIn("symbolic link", err.getvalue())
        self.assertEqual(arc.read_bytes(), orig)

        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            rc = W.main(["add", str(arc), "--receipt", str(receipt),
                         f"data\\cli.bin={payload}"])
        self.assertEqual(rc, 0, err.getvalue())
        self.assertTrue(receipt.is_file())
        # Receipt JSON must be valid and contain no payload bytes
        rec_text = receipt.read_text()
        self.assertNotIn("cli-payload", rec_text)
        json.loads(rec_text)

        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            rc = W.main(["strip", str(arc), str(receipt)])
        self.assertEqual(rc, 0, err.getvalue())
        self.assertEqual(arc.read_bytes(), orig)


class NativeCReaderTests(unittest.TestCase):
    """Compile tests/w95/mpq_write_reader.c against runtime/src/mpq.c and
    verify the native C reader reads every file written by mpq_write.py."""

    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory(prefix="d2r-mpq-creader-")
        cls.tmp = Path(cls._tmp.name)
        cls.exe = cls.tmp / "mpq_write_reader"
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            cls.skip_reason = "no C compiler on PATH"
            return
        cmd = [
            cc, "-std=c11", "-O2", "-I", str(REPO_ROOT / "runtime" / "include"),
            str(REPO_ROOT / "tests" / "w95" / "mpq_write_reader.c"),
            str(REPO_ROOT / "runtime" / "src" / "mpq.c"),
            str(REPO_ROOT / "runtime" / "src" / "sha256.c"),
            "-lz", "-lbz2", "-pthread", "-o", str(cls.exe),
        ]
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode != 0:
            cls.skip_reason = f"could not build mpq_write_reader: {p.stderr.strip()}"
        else:
            cls.skip_reason = None

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def test_c_reader_matches_python_reader(self):
        if self.skip_reason:
            self.skipTest(self.skip_reason)
        arc = self.tmp / "c_test.mpq"
        # 8 files + (listfile) = 9 entries -> build_mpq allocates 16 hash slots (7 free)
        existing = [
            ("data\\pre\\a.txt", b"pre-existing content A\n"),
            ("data\\pre\\b.bin", bytes((i * 17) & 0xFF for i in range(5000))),
            *((f"data\\pre\\pad{i}.bin", f"pad-{i}-data".encode("ascii")) for i in range(6)),
        ]
        arc.write_bytes(mpq.build_mpq(existing, version=1, header_at=0))

        classic = cdkey.encode(cdkey.payload_for("X82294NK8BCFG8FN"))
        owner = cdkey.encode(cdkey.payload_for("Synthetic Owner"))
        exp = cdkey.encode(cdkey.payload_for("7BKKT2EDCXG7W9WWR88W686RG7"))
        big = bytes((i * 53 + 7) & 0xFF for i in range(9000))

        W.add_files(str(arc), [
            (cdkey.CLASSIC_FALLBACK, classic),
            (cdkey.EXPANSION_ARCHIVE_PATH, exp),
            ("data\\big_sectored.bin", big),
        ], encoding=W.SECTORED)
        W.add_files(str(arc), [
            (cdkey.OWNER_FALLBACK, owner),
            ("data\\big_raw.bin", big),
        ], encoding=W.RAW)

        expected = {
            "data\\pre\\a.txt": existing[0][1],
            "data\\pre\\b.bin": existing[1][1],
            cdkey.CLASSIC_FALLBACK: classic,
            cdkey.OWNER_FALLBACK: owner,
            cdkey.EXPANSION_ARCHIVE_PATH: exp,
            "data\\big_sectored.bin": big,
            "data\\big_raw.bin": big,
        }
        names = list(expected.keys())
        p = subprocess.run([str(self.exe), str(arc), *names], capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)

        with open(arc, "rb") as fh:
            py_arc = mpq.MpqArchive(fh, str(arc))

        lines = p.stdout.strip().splitlines()
        self.assertEqual(len(lines), len(names))
        for line in lines:
            status, name, size_s, digest = line.split("\t")
            self.assertEqual(status, "OK", line)
            py_bytes = py_arc.read(name)
            self.assertEqual(py_bytes, expected[name], name)
            self.assertEqual(int(size_s), len(py_bytes), name)
            self.assertEqual(digest, _sha256(py_bytes), name)


if __name__ == "__main__":
    unittest.main(verbosity=2)
