#!/usr/bin/env python3
"""Tests for tools/mpq.py (attributes) support + CRC verification.

Wave 44 glm2-mpq-attributes. Layers, mirroring tests/glm_wave2 conventions:

  1. build_attributes() / parse_attributes() round trips (v100 layout as
     pinned against the real 1.14d patcher MPQs + classic 0/1/2 layout)
  2. Archive-level verification on authored tiny MPQs: all-OK fixture,
     one synthetically corrupted CRC entry -> BAD, archive without
     (attributes) -> ABSENT, corrupt (attributes) payload -> unreadable
  3. `mpq.py verify` CLI: exit codes and report lines (subprocess)
  4. FLAG_SECTOR_CRC per-sector Adler-32 verification over an authored
     multi-sector fixture (plain + encrypted): OK / BAD / EMPTY / short
  5. Optional REAL run against the shipped 1.14d LoD patcher MPQ
     (embedded archive; read-only). SKIPPED — never failed — when the
     pack file is absent. Pins the honest real outcome: every data file
     OK, exactly one BAD = the stale (signature) placeholder, one ABSENT
     = the (attributes) self-reference zero entry.

Run:  python3 tests/glm_wave2/mpq_attributes_test.py
"""
from __future__ import annotations

import io
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

import mpq  # noqa: E402
from mpq import (  # noqa: E402
    FLAG_COMPRESS, FLAG_ENCRYPTED, FLAG_EXISTS, FLAG_SECTOR_CRC, MpqArchive,
    MpqError, build_attributes, build_test_mpq, hash_string,
    parse_attributes, verify_archive,
)

# Shipped 1.14d LoD patcher (embedded MPQ at 0x29000, read-only evidence)
REAL_MPQ = os.environ.get(
    "MPQ_ATTRIBUTES_REAL_MPQ",
    "/data/d2-recomp-priv/pack/"
    "Diablo.II.Lord.Of.Destruction.v1.14d.Patch/LODPatch_114d.exe")


def write_fixture(blob: bytes) -> str:
    tmp = tempfile.mkdtemp(prefix="mpq-attributes-test-")
    path = os.path.join(tmp, "fixture.mpq")
    with open(path, "wb") as fh:
        fh.write(blob)
    return path


def build_attrs_mpq(corrupt_slot: int | None = None,
                    zero_slot: int | None = None,
                    attributes_payload: bytes | None = None) -> bytes:
    """Tiny 4-block MPQ: data\\a.txt, b.bin, (listfile), (attributes).

    The (attributes) payload carries v100 CRC32 + FILETIME arrays (one
    entry per block slot); corrupt_slot flips a CRC entry, zero_slot
    forces the Blizzard "not set" sentinel.
    """
    a_data = b"alpha " * 40
    b_data = bytes(range(256)) * 3
    listfile = b"data\\a.txt\r\nb.bin\r\n"
    files = [("data\\a.txt", a_data, FLAG_EXISTS, None),
             ("b.bin", b_data, FLAG_EXISTS, None),
             ("(listfile)", listfile, FLAG_EXISTS, None)]
    if attributes_payload is None:
        crcs = [zlib.crc32(a_data) & 0xFFFFFFFF,
                zlib.crc32(b_data) & 0xFFFFFFFF,
                zlib.crc32(listfile) & 0xFFFFFFFF,
                0]  # (attributes) cannot contain its own CRC
        if corrupt_slot is not None:
            crcs[corrupt_slot] ^= 0xDEADBEEF
        if zero_slot is not None:
            crcs[zero_slot] = 0
        attributes_payload = build_attributes(
            4, crcs=crcs, filetimes=[111, 222, 333, 0])
    files.append(("(attributes)", attributes_payload, FLAG_EXISTS, None))
    return build_test_mpq(files)


class RoundTripTests(unittest.TestCase):
    def test_v100_round_trip(self):
        crcs = [0x12345678, 0x9ABCDEF0, 0, 4, 5]
        times = [1000, 2000, 0, 4000, 5000]
        blob = build_attributes(5, crcs=crcs, filetimes=times)
        self.assertEqual(len(blob), 8 + 5 * 4 + 5 * 8)
        at = parse_attributes(blob, 5)
        self.assertEqual(at.version, 100)
        self.assertEqual(at.flags, 0x3)
        self.assertEqual(at.crcs, crcs)
        self.assertEqual(at.filetimes, times)
        self.assertIn("crcs[5]", at.describe())
        self.assertIn("filetimes[5]", at.describe())
        self.assertIsNone(at.crc_of(99))

    def test_v100_array_order_and_padding(self):
        blob = build_attributes(4, filetimes=[7, 8], patch_times=[9])
        at = parse_attributes(blob, 4)
        self.assertEqual(at.flags, 0x2 | 0x4)
        self.assertEqual(at.filetimes, [7, 8, 0, 0])
        self.assertEqual(at.patch_times, [9, 0, 0, 0])
        self.assertIsNone(at.crcs)

    def test_v100_truncated_array_rejected(self):
        blob = build_attributes(4, crcs=[1, 2, 3, 4])
        with self.assertRaises(MpqError):
            parse_attributes(blob[:-3], 4)

    def test_v100_unknown_flag_bits_tolerated(self):
        blob = bytearray(build_attributes(2, crcs=[1, 2]))
        struct.pack_into("<I", blob, 4, 0x1 | 0x40)  # unknown bit 0x40
        at = parse_attributes(bytes(blob), 2)
        self.assertEqual(at.crcs, [1, 2])
        self.assertEqual(at.flags, 0x41)

    def test_classic_layout_size_fields(self):
        # StormLib-era v0: version, flags, checksum bytes, delete-tick bytes
        crcs = [0x01020304, 0x05060708]
        blob = struct.pack("<IIII", 0, 0x1, 8, 0) + struct.pack("<2I", *crcs)
        at = parse_attributes(blob, 2)
        self.assertEqual(at.version, 0)
        self.assertEqual(at.crcs, crcs)
        self.assertIsNone(at.filetimes)

    def test_classic_layout_md5_and_validation(self):
        md5 = bytes(range(16))
        blob = struct.pack("<IIIII", 1, 0x3, 0, 8, 16) \
            + struct.pack("<Q", 77) + md5
        at = parse_attributes(blob, 1)
        self.assertEqual(at.filetimes, [77])
        self.assertEqual(at.md5s, [md5])
        with self.assertRaises(MpqError):  # checksum size not a multiple of 4
            parse_attributes(struct.pack("<IIII", 0, 1, 3, 0), 2)
        with self.assertRaises(MpqError):  # array runs past the payload
            parse_attributes(struct.pack("<IIII", 0, 1, 8, 0) + b"\x00" * 4, 2)
        with self.assertRaises(MpqError):  # shorter than the header
            parse_attributes(b"\x00" * 4, 2)


class ArchiveVerifyTests(unittest.TestCase):
    def test_all_ok_fixture(self):
        arc = MpqArchive(io.BytesIO(build_attrs_mpq()), "<ok>")
        at = arc.attributes()
        self.assertEqual(at.describe(), "v100 flags=0x3 crcs[4] filetimes[4]")
        self.assertIs(arc.attributes(), at)  # cached
        rows, s = verify_archive(arc)
        self.assertEqual([r["name"] for r in rows],
                         ["data\\a.txt", "b.bin", "(listfile)",
                          "(attributes)"])
        self.assertEqual([r["status"] for r in rows],
                         ["OK", "OK", "OK", "ABSENT"])
        self.assertEqual(rows[3]["note"],
                         "zero entry (placeholder slot / self-reference)")
        self.assertEqual((s["files"], s["ok"], s["bad"], s["absent"]),
                         (4, 3, 0, 1))

    def test_corrupted_crc_is_bad(self):
        arc = MpqArchive(io.BytesIO(build_attrs_mpq(corrupt_slot=1)), "<bad>")
        rows, s = verify_archive(arc)
        by_name = {r["name"]: r for r in rows}
        self.assertEqual(by_name["b.bin"]["status"], "BAD")
        self.assertEqual(by_name["b.bin"]["stored_crc"],
                         (zlib.crc32(bytes(range(256)) * 3) & 0xFFFFFFFF)
                         ^ 0xDEADBEEF)
        self.assertEqual(by_name["b.bin"]["actual_crc"],
                         zlib.crc32(bytes(range(256)) * 3) & 0xFFFFFFFF)
        self.assertEqual(by_name["data\\a.txt"]["status"], "OK")
        self.assertEqual(s["bad"], 1)

    def test_zero_entry_is_absent_not_bad(self):
        arc = MpqArchive(io.BytesIO(build_attrs_mpq(zero_slot=1)), "<zero>")
        rows, _s = verify_archive(arc)
        self.assertEqual(rows[1]["status"], "ABSENT")
        self.assertIn("zero entry", rows[1]["note"])

    def test_archive_without_attributes(self):
        blob = build_test_mpq([("x", b"plain", FLAG_EXISTS, None)])
        arc = MpqArchive(io.BytesIO(blob), "<none>")
        self.assertIsNone(arc.attributes())
        self.assertIsNone(arc.attributes_error())
        rows, s = verify_archive(arc)
        self.assertEqual([r["status"] for r in rows], ["ABSENT"])
        self.assertEqual(s["table"], "absent")
        self.assertEqual(s["bad"], 0)

    def test_corrupt_attributes_payload_is_unreadable(self):
        blob = build_attrs_mpq(attributes_payload=b"\x64\x00\x00\x00")
        arc = MpqArchive(io.BytesIO(blob), "<junk>")
        self.assertIsNone(arc.attributes())
        self.assertIn("shorter than the 8-byte header", arc.attributes_error())
        _rows, s = verify_archive(arc)
        self.assertTrue(s["table"].startswith("unreadable ("))
        self.assertEqual(s["bad"], 0)  # cannot verify != evidence of damage

    def test_truncated_attributes_array(self):
        payload = build_attributes(3, crcs=[1, 2, 3])[:-5]
        blob = build_attrs_mpq(attributes_payload=payload)
        arc = MpqArchive(io.BytesIO(blob), "<cut>")
        self.assertIsNone(arc.attributes())
        self.assertIn("crcs array wants", arc.attributes_error())


class CliTests(unittest.TestCase):
    def run_verify(self, blob, *extra):
        path = write_fixture(blob)
        self.addCleanup(os.remove, path)
        return subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mpq.py"), "verify",
             path, *extra], capture_output=True, text=True, timeout=120)

    def test_cli_all_ok_exit_0(self):
        p = self.run_verify(build_attrs_mpq())
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("(attributes) : v100 flags=0x3 crcs[4] filetimes[4]",
                      p.stdout)
        self.assertIn("--- verify: 4 file(s) | crc OK=3 BAD=0 ABSENT=1 "
                      "UNREADABLE=0", p.stdout)

    def test_cli_corrupt_exit_1(self):
        p = self.run_verify(build_attrs_mpq(corrupt_slot=1))
        self.assertEqual(p.returncode, 1)
        self.assertRegex(p.stdout, r"BAD\s+b\.bin\s+stored=0x")
        self.assertIn("crc OK=2 BAD=1", p.stdout)

    def test_cli_single_file(self):
        p = self.run_verify(build_attrs_mpq(corrupt_slot=1), "--file", "b.bin")
        self.assertEqual(p.returncode, 1)
        self.assertIn("BAD", p.stdout)
        self.assertNotIn("data\\a.txt", p.stdout)
        p = self.run_verify(build_attrs_mpq(), "--file", "data\\a.txt")
        self.assertEqual(p.returncode, 0)
        self.assertIn("OK", p.stdout)
        p = self.run_verify(build_attrs_mpq(), "--file", "nope.bin")
        self.assertEqual(p.returncode, 1)
        self.assertIn("not found: nope.bin", p.stderr)

    def test_cli_absent_table_exit_0(self):
        blob = build_test_mpq([("x", b"plain", FLAG_EXISTS, None)])
        p = self.run_verify(blob)
        self.assertEqual(p.returncode, 0)
        self.assertIn("(attributes) : absent", p.stdout)
        self.assertIn("crc OK=0 BAD=0 ABSENT=1", p.stdout)


# ---------------------------------------------------------------------------
# FLAG_SECTOR_CRC per-sector Adler-32 verification (authored fixture)
# ---------------------------------------------------------------------------

def _enc(data: bytes, seed: int) -> bytes:
    """Encrypt complete dwords, leave a 1..3-byte tail plain (MPQ rule)."""
    whole = len(data) & ~3
    return mpq.encrypt_words(
        list(struct.unpack("<%dI" % (whole // 4), data[:whole])), seed) \
        + data[whole:]


def build_sector_mpq(name="sec.bin", units=None, fsize=0, flags=0,
                     crc_payload=b"", encrypted=False,
                     extra_files=()):
    """One-file MPQ v1 with 512-byte sectors; sector checksums are
    Adler-32 over the STORED (pre-encryption) unit bytes, per StormLib's
    writer and docs/research/mpq-notes.md. extra_files are additional
    stored (name, data) members (e.g. a (listfile), as the real
    archives carry, so member names resolve for key derivation)."""
    flags |= FLAG_EXISTS
    count = len(units) + 1 + bool(flags & FLAG_SECTOR_CRC)
    offsets = [4 * count]
    for unit in units:
        offsets.append(offsets[-1] + len(unit))
    if flags & FLAG_SECTOR_CRC:
        offsets.append(offsets[-1] + len(crc_payload))
    table = struct.pack("<%dI" % count, *offsets)
    key = hash_string(name, 3)
    if encrypted:
        payload = _enc(table, (key - 1) & 0xFFFFFFFF) + b"".join(
            _enc(u, (key + i) & 0xFFFFFFFF) for i, u in enumerate(units)) \
            + crc_payload
    else:
        payload = table + b"".join(units) + crc_payload
    blocks = [(32, len(payload), fsize, flags)]
    body = bytearray(payload)
    pos = 32 + len(payload)
    for ename, edata in extra_files:
        body += edata
        blocks.append((pos, len(edata), len(edata), FLAG_EXISTS))
        pos += len(edata)
    block_words = []
    for off, csize, fsz, bflags in blocks:
        block_words += [off, csize, fsz, bflags]
    nblocks = len(blocks)
    hash_size = 1
    while hash_size < nblocks:
        hash_size <<= 1
    slots = [[0xFFFFFFFF] * 4 for _ in range(hash_size)]
    for i, (bname, _d) in enumerate([(name, None)] + list(extra_files)):
        idx = hash_string(bname, 0) & (hash_size - 1)
        while slots[idx][3] != 0xFFFFFFFF:
            idx = (idx + 1) % hash_size
        slots[idx] = [hash_string(bname, 1), hash_string(bname, 2), 0, i]
    block_pos = pos
    hash_pos = block_pos + 4 * len(block_words)
    header = b"MPQ\x1a" + struct.pack("<IIHHIIII", 32, hash_pos + 16 * hash_size,
                                      0, 0, hash_pos, block_pos,
                                      hash_size, nblocks)
    out = bytearray(header) + body
    out += mpq.encrypt_words(block_words, hash_string("(block table)", 3))
    out += mpq.encrypt_words([v for slot in slots for v in slot],
                             hash_string("(hash table)", 3))
    return bytes(out)


def sector_fixture(encrypted=False, corrupt_word=None, empty_payload=False,
                   short_payload=False):
    """3-sector compressed file: 512 + 512 + 5 bytes of content."""
    data = bytes(range(256)) * 4 + b"TAIL!"
    units = [b"\x02" + zlib.compress(data[:512]),
             b"\x02" + zlib.compress(data[512:1024]), b"TAIL!"]
    assert len(data) == 1029 and len(units) == 3
    checksums = [zlib.adler32(u) & 0xFFFFFFFF for u in units]
    if corrupt_word is not None:
        checksums[corrupt_word] ^= 0xBADBAD00
    payload = b"" if empty_payload else \
        struct.pack("<%dI" % len(units), *checksums)
    if short_payload:
        payload = payload[:3]
    flags = FLAG_COMPRESS | FLAG_SECTOR_CRC
    if encrypted:
        flags |= FLAG_ENCRYPTED
    blob = build_sector_mpq(units=units, fsize=len(data), flags=flags,
                            crc_payload=payload, encrypted=encrypted,
                            extra_files=[("(listfile)", b"sec.bin\r\n")])
    return blob, data


class SectorCrcTests(unittest.TestCase):
    def test_sector_crc_ok_and_round_trip(self):
        for encrypted in (False, True):
            blob, data = sector_fixture(encrypted=encrypted)
            arc = MpqArchive(io.BytesIO(blob), f"<sec enc={encrypted}>")
            self.assertEqual(arc.read("sec.bin"), data)  # refactor sanity
            rows, s = verify_archive(arc)
            self.assertEqual([r["name"] for r in rows],
                             ["sec.bin", "(listfile)"])
            self.assertEqual([r["status"] for r in rows],
                             ["ABSENT", "ABSENT"])  # no (attributes)
            self.assertEqual(rows[0]["sector"]["status"], "OK")
            self.assertEqual(rows[0]["sector"]["count"], 3)
            self.assertIsNone(rows[1]["sector"])  # listfile: no SECTOR_CRC
            self.assertEqual((s["sector_files"], s["sector_ok"],
                              s["sector_bad"], s["sector_empty"]), (1, 1, 0, 0))

    def test_sector_crc_corruption_detected(self):
        blob, _data = sector_fixture(encrypted=True, corrupt_word=1)
        arc = MpqArchive(io.BytesIO(blob), "<sec-bad>")
        rows, s = verify_archive(arc)
        sec = rows[0]["sector"]
        self.assertEqual(sec["status"], "BAD")
        self.assertEqual(len(sec["bad"]), 1)
        idx, stored, actual = sec["bad"][0]
        self.assertEqual(idx, 1)
        self.assertNotEqual(stored, actual)
        self.assertEqual(s["sector_bad"], 1)

    def test_sector_crc_empty_and_short_payload(self):
        blob, _data = sector_fixture(empty_payload=True)
        rows, s = verify_archive(MpqArchive(io.BytesIO(blob), "<empty>"))
        self.assertEqual(rows[0]["sector"]["status"], "EMPTY")
        self.assertEqual(s["sector_empty"], 1)
        blob, _data = sector_fixture(short_payload=True)
        rows, s = verify_archive(MpqArchive(io.BytesIO(blob), "<short>"))
        self.assertEqual(rows[0]["sector"]["status"], "BAD")
        self.assertIn("payload 3 bytes, want 12", rows[0]["sector"]["error"])
        self.assertEqual(s["sector_bad"], 1)

    def test_sector_flag_without_payload_flag_is_none(self):
        blob = build_test_mpq([("x", b"data", FLAG_EXISTS, None)])
        rows, _s = verify_archive(MpqArchive(io.BytesIO(blob), "<plain>"))
        self.assertIsNone(rows[0]["sector"])


@unittest.skipUnless(os.path.isfile(REAL_MPQ),
                     "no 1.14d pack tree on this machine (opt-in real run)")
class RealRunTests(unittest.TestCase):
    """Real 1.14d LoD patcher MPQ (embedded at 0x29000), read-only.

    Pins the shipped evidence: v100 table, every data/program file CRC OK,
    exactly one BAD = the stale (signature) placeholder, one ABSENT = the
    (attributes) zero self-entry. See docs/fleet/MPQ_ATTRIBUTES.md.
    """

    def test_real_lod_patch_verify(self):
        proc = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "mpq.py"), "verify",
             REAL_MPQ], capture_output=True, text=True, timeout=600)
        self.assertEqual(proc.returncode, 1)  # the (signature) BAD is real
        self.assertIn("(attributes) : v100 flags=0x3 crcs[227] filetimes[227]",
                      proc.stdout)
        self.assertIn("--- verify: 226 file(s) | crc OK=224 BAD=1 ABSENT=1 "
                      "UNREADABLE=0", proc.stdout)
        self.assertRegex(proc.stdout,
                         r"BAD\s+\(signature\)\s+stored=0x0FC2BB52")
        self.assertRegex(proc.stdout,
                         r"OK\s+\(listfile\)\s+crc=0xE4A94DB4")
        # a real game data table with its shipped CRC32 (identity-grade key)
        self.assertRegex(proc.stdout,
                         r"OK\s+monstats\.txt\s+crc=0x7B3F5B06")


if __name__ == "__main__":
    unittest.main(verbosity=2)
