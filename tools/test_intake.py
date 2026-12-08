#!/usr/bin/env python3
"""Synthetic intake provenance and CLI checks; no game files are required."""
from __future__ import annotations

import contextlib
import io
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

import intake
import mpq


class IntakeTests(unittest.TestCase):
    def setUp(self):
        parent = intake.REPO_ROOT / "build/intake-tests"
        parent.mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(dir=parent)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def run_chain(self, steps, headers, base=None, copies=None):
        report = {}
        data = {"classic": ([], [], headers, [])}
        finals, loose, stats, logs = intake.walk_chains(
            {"data\\test.bin": steps}, data, lambda _: base,
            lambda _: copies or [], report=report)
        return finals, stats, report["data\\test.bin"]

    def full(self, value):
        return mpq.PatchHeader(0x104, True, 0, 0, len(value), 0, value)

    def delta(self, source=b"base", result_size=4):
        return mpq.PatchHeader(4, False, zlib.crc32(source) & 0xffffffff,
                               len(source), result_size, 0, b"undecoded")

    def test_equal_size_and_matching_source_do_not_establish_result_bytes(self):
        finals, stats, fact = self.run_chain(
            [("classic:L1", "delta")], {"delta": self.delta()}, b"base",
            [("base_archive", b"base")])
        self.assertEqual(finals["data\\test.bin"], b"base")
        self.assertEqual(fact["status"], "base_retained_unverified")
        self.assertEqual(fact["steps"][0]["source_match"], "base_archive")
        self.assertEqual(stats["unverified"], 1)

    def test_later_full_payload_establishes_terminal_bytes(self):
        finals, stats, fact = self.run_chain(
            [("classic:L1", "delta"), ("classic:L2", "full")],
            {"delta": self.delta(), "full": self.full(b"new")}, b"base")
        self.assertEqual(finals["data\\test.bin"], b"new")
        self.assertEqual(fact["status"], "full_payload")
        self.assertEqual(stats["unverified"], 0)
        self.assertEqual(len(fact["steps"]), 2)

    def test_delta_after_full_retains_uncertain_content(self):
        _, stats, fact = self.run_chain(
            [("classic:L1", "full"), ("classic:L2", "delta")],
            {"delta": self.delta(), "full": self.full(b"base")})
        self.assertEqual(fact["status"], "retained_unverified")
        self.assertEqual(stats["unverified"], 1)

    def test_missing_payload_and_unresolved_target_are_counted(self):
        finals, stats, fact = self.run_chain([("classic:L1", "missing")], {})
        self.assertEqual(finals, {})
        self.assertEqual(stats["missing_payload"], 1)
        self.assertEqual(stats["unresolved"], 1)
        self.assertEqual(fact["status"], "unresolved")
        self.assertTrue(fact["issues"])

    def test_invalid_full_payload_cannot_be_verified(self):
        header = self.full(b"content")
        header.result_size += 1
        _, stats, fact = self.run_chain([("classic:L1", "full")], {"full": header})
        self.assertEqual(stats["missing_payload"], 1)
        self.assertEqual(fact["steps"][0]["status"], "invalid_full_size")

    def pack(self, lines="Game.exe;Game.exe\r\n*\r\n", extra=None):
        pack = self.root / "pack"
        old = mpq.build_mpq([("data\\base.bin", b"base")])
        empty = mpq.build_mpq([])
        base = [("Common\\" + n, empty) for n in intake.BASE_MPQS]
        lod = [("Common\\" + n, empty) for n in intake.LOD_MPQS]
        lod += [("Common\\patch_d2.mpq", old)]
        lod += [("PC\\" + n, b"base loose") for n in (
            "Diablo II.exe", "D2.LNG", "Game.exe", "binkw32.dll",
            "SmackW32.dll", "ijl11.dll")]
        lod += [("Files\\Win32\\Uninstall\\" + n, b"base uninstall")
                for n in intake.UNINSTALL_FILES]

        def write(rel, members):
            path = pack / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(mpq.build_mpq(members))

        write(intake.TOME_BASE, base)
        write(intake.TOME_LOD, lod)
        for tag, rel in (("classic", intake.PATCH_D2), ("LoD", intake.PATCH_LOD)):
            payload = tag.encode() + b" full payload"
            wrapped = struct.pack("<HHIIIQ", 24, 0x104, 0, 0, len(payload), 0) + payload
            members = [("patch.lst", lines.encode()),
                       ("prepatch.lst", b"extract BNUpdate.exe\r\nextract Patch.txt\r\n"),
                       ("revert.lst", b"data\\base.bin;unused\r\n"),
                       ("Game.exe", wrapped), ("BNUpdate.exe", tag.encode() + b" updater"),
                       ("Patch.txt", tag.encode() + b" notes")]
            members += extra or []
            write(rel, members)
        return pack

    def assemble(self, pack, dest=None):
        dest = dest or self.root / "candidate"
        with contextlib.redirect_stdout(io.StringIO()):
            rc = intake.main([str(pack), str(dest)])
        return rc, json.loads((dest / "INTAKE_REPORT.json").read_text()), dest

    def test_complete_full_payload_fixture_and_prepatch_lod_precedence(self):
        rc, report, dest = self.assemble(self.pack())
        self.assertEqual(rc, 0)
        self.assertEqual(report["status"], "assembled")
        self.assertEqual((dest / "Game.exe").read_bytes(), b"LoD full payload")
        self.assertEqual((dest / "BNUpdate.exe").read_bytes(), b"LoD updater")
        self.assertEqual((dest / "Patch.txt").read_bytes(), b"LoD notes")
        self.assertIn("candidate", (dest / "MANIFEST.txt").read_text().lower())

    def test_missing_payload_returns_incomplete_even_with_available_base(self):
        rc, report, _ = self.assemble(self.pack(
            "data\\base.bin;missing\r\nGame.exe;Game.exe\r\n*\r\n"))
        self.assertEqual(rc, 2)
        self.assertEqual(report["status"], "incomplete")
        self.assertEqual(report["targets"]["data\\base.bin"]["status"],
                         "base_retained_unverified")

    def test_unresolved_missing_target_is_retained_in_report(self):
        rc, report, _ = self.assemble(self.pack("data\\absent.bin;missing\r\n*\r\n"))
        self.assertEqual(rc, 2)
        self.assertEqual(report["stats"]["unresolved"], 1)

    def test_corrupt_control_line_returns_incomplete(self):
        rc, report, _ = self.assemble(self.pack("broken;line;too;many\r\n*\r\n"))
        self.assertEqual(rc, 2)
        self.assertEqual(report["problems"][0]["kind"], "corrupt_control_line")

    def test_report_keeps_all_delta_steps_beyond_console_limit(self):
        steps = [(f"classic:L{i}", "delta") for i in range(50)]
        _, _, fact = self.run_chain(steps, {"delta": self.delta()}, b"base")
        self.assertEqual(len(fact["steps"]), 50)

    def test_output_confinement_and_patch_path_validation(self):
        with self.assertRaisesRegex(ValueError, "ignored"):
            intake.destination(str(intake.REPO_ROOT / "outside"))
        with tempfile.TemporaryDirectory() as outside:
            link = self.root / "escape"
            link.symlink_to(outside, target_is_directory=True)
            with self.assertRaisesRegex(ValueError, "ignored"):
                intake.destination(str(link / "candidate"))
            dest = self.root / "candidate"
            dest.mkdir()
            (dest / "d2char.mpq").symlink_to(Path(outside) / "unexpected")
            with self.assertRaisesRegex(ValueError, "symlink escapes"):
                self.assemble(self.pack(), dest)
            self.assertFalse((Path(outside) / "unexpected").exists())
        lines, bad = intake.parse_patch_lst(b"..\\escape;file\r\n*\r\n", "test")
        self.assertFalse(lines)
        self.assertEqual(len(bad), 1)

    def test_writer_listfile_preserves_eight_bit_member_names(self):
        archive = mpq.MpqArchive(mpq.build_mpq([("würt.txt", b"content")]))
        self.assertIn("würt.txt", [name for name, _ in archive.files()])
        self.assertEqual(archive.read("würt.txt"), b"content")


if __name__ == "__main__":
    unittest.main()
