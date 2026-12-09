#!/usr/bin/env python3
"""Synthetic tests for tools/first_run/restore_game_data.py.

Stdlib only. Every archive here is built in memory by tools/mpq.py's
writer from short ASCII strings: no game bytes are read or written. The
fixtures mirror the pack layout tools/intake.py expects (two tomes + two
patchers) so the real pipeline (intake.py subprocess, the LoD tree mirror,
the no-overwrite installer and the pin verifier) runs end to end.

Run:  python3 tools/first_run/restore_game_data_test.py
Scratch: $D2R_RESTORE_TEST_DIR (default build/restore-game-data-tests/),
one temporary directory per test, removed afterwards.
"""
from __future__ import annotations

import ast
import contextlib
import datetime
import hashlib
import io
import json
import os
import re
import stat
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(REPO / "tools"))
import restore_game_data as restore  # noqa: E402
import intake  # noqa: E402
import mpq  # noqa: E402

SCRATCH = Path(os.environ.get("D2R_RESTORE_TEST_DIR",
                              REPO / "build" / "restore-game-data-tests"))


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


# --------------------------------------------------------------------------
# synthetic pack
# --------------------------------------------------------------------------

class Fixture:
    """A pack-shaped tree of synthetic archives + matching pin table."""

    def __init__(self, root: Path, *, tomes_in_pack=False, bad_crc=False):
        self.root = root
        self.pack = root / "pack"
        self.downloads = root / "downloads"
        self.old_pd2 = mpq.build_mpq([("data\\base.bin", b"synthetic 1.14b layer")])
        self.data_mpqs = {n: mpq.build_mpq([(f"data\\{n}.txt", f"synthetic {n}".encode())])
                          for n in intake.BASE_MPQS + intake.LOD_MPQS}
        self.game_114b = b"MZ synthetic 1.14b image"
        self.storm = b"MZ synthetic DLL-era Storm"
        self.renamed = b"MZ synthetic module stored under an unexpected name"
        self.macho = b"\xce\xfa\xed\xfe synthetic mach-o"
        self.lod_full = b"LoD full payload"
        classic = [("Common\\" + n, self.data_mpqs[n]) for n in intake.BASE_MPQS]
        classic += [("Common\\patch_d2.mpq", self.old_pd2),
                    ("PC\\Game.exe", b"MZ synthetic classic image")]
        if bad_crc:
            # (attributes) with a wrong CRC32 for block 0 (blocks: the named
            # members in order, then (attributes), then (listfile))
            nblocks = len(classic) + 2
            crcs = [(zlib.crc32(classic[0][1]) ^ 1) & 0xFFFFFFFF]
            classic.append(("(attributes)", mpq.build_attributes(nblocks, crcs=crcs)))
        lod = [("Common\\" + n, self.data_mpqs[n]) for n in intake.LOD_MPQS]
        lod += [("Common\\patch_d2.mpq", self.old_pd2),
                ("PC\\Game.exe", self.game_114b),
                ("PC\\Diablo II.exe", b"MZ synthetic launcher"),
                ("PC\\D2.LNG", b"MZ synthetic lng"),
                ("PC\\binkw32.dll", b"MZ synthetic bink"),
                ("PC\\SmackW32.dll", b"MZ synthetic smack"),
                ("PC\\ijl11.dll", b"MZ synthetic ijl"),
                ("PC-100x\\Storm.dll", self.storm),
                ("PC-100x\\Renamed.dll", self.renamed),
                ("MAC\\Diablo II.app\\Contents\\MacOS\\Diablo II", self.macho)]
        lod += [("Files\\Win32\\Uninstall\\" + n, b"synthetic uninstall")
                for n in intake.UNINSTALL_FILES]
        self.tome_classic = mpq.build_mpq(classic)
        self.tome_lod = mpq.build_mpq(lod)
        tome_dir = self.pack if tomes_in_pack else self.downloads
        self.classic_path = self._write(
            tome_dir / ("Diablo.II.v1.14b" if tomes_in_pack else "classic")
            / "Installer Tome.mpq", self.tome_classic)
        self.lod_path = self._write(
            tome_dir / ("Diablo.II.Lord.Of.Destruction.v1.14b" if tomes_in_pack else "lod")
            / "Installer Tome.mpq", self.tome_lod)
        if not tomes_in_pack:   # today's state: dangling symlinks in the pack
            for rel in (intake.TOME_BASE, intake.TOME_LOD):
                link = self.pack / rel
                link.parent.mkdir(parents=True, exist_ok=True)
                link.symlink_to(root / "agent-archives-gone" / "Installer Tome.mpq")
        self.patchers = {}
        for tag, rel in (("classic", intake.PATCH_D2), ("LoD", intake.PATCH_LOD)):
            payload = tag.encode() + b" full payload"
            wrapped = struct.pack("<HHIIIQ", 24, 0x104, 0, 0, len(payload), 0) + payload
            members = [("patch.lst", b"Game.exe;Game.exe\r\n*\r\n"),
                       ("prepatch.lst", b"extract BNUpdate.exe\r\nextract Patch.txt\r\n"),
                       ("revert.lst", b"data\\base.bin;unused\r\n"),
                       ("Game.exe", wrapped),
                       ("BNUpdate.exe", tag.encode() + b" updater"),
                       ("Patch.txt", tag.encode() + b" notes")]
            blob = mpq.build_mpq(members)
            self.patchers[tag] = blob
            self._write(self.pack / rel, blob)

    @staticmethod
    def _write(path: Path, data: bytes) -> Path:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def pins(self, **overrides) -> dict:
        def members(names, extra):
            out = {f"Common\\{n}": {"size": len(self.data_mpqs[n])} for n in names}
            out.update(extra)
            return out
        inputs = {
            "tome_classic": {
                "rel": intake.TOME_BASE, "flag": "--tome-classic",
                "label": "classic tome", "supply": "classic tome", "sources": [],
                "signature_member": "Common\\d2data.mpq",
                "members": members(intake.BASE_MPQS, {"Common\\patch_d2.mpq": {
                    "size": len(self.old_pd2), "sha256": sha(self.old_pd2)}})},
            "tome_lod": {
                "rel": intake.TOME_LOD, "flag": "--tome-lod",
                "label": "LoD tome", "supply": "LoD tome", "sources": [],
                "size": len(self.tome_lod), "sha256": sha(self.tome_lod),
                "signature_member": "Common\\d2exp.mpq",
                "members": members(intake.LOD_MPQS, {
                    "PC\\Game.exe": {"size": len(self.game_114b),
                                     "sha256": sha(self.game_114b)}})},
            "patch_classic": {"rel": intake.PATCH_D2, "flag": None,
                              "label": "classic patcher", "supply": "x", "sources": [],
                              "sha256": sha(self.patchers["classic"])},
            "patch_lod": {"rel": intake.PATCH_LOD, "flag": None,
                          "label": "LoD patcher", "supply": "x", "sources": [],
                          "sha256": sha(self.patchers["LoD"])},
        }
        files = [
            {"path": "game/1.14b/PC/Game.exe", "class": "required", "sources": [],
             "size": len(self.game_114b), "sha256": sha(self.game_114b)},
            {"path": "game/1.14b/PC-100x/Storm.dll", "class": "required",
             "sources": [], "sha256": sha(self.storm)},
            # no tome member has this name: placed by content
            {"path": "game/1.14b/PC-100x/Fog.dll", "class": "required",
             "sources": [], "sha256": sha(self.renamed)},
            {"path": "game/1.14b/MAC/Diablo II", "class": "required", "sources": [],
             "size": len(self.macho), "sha256_prefix": sha(self.macho)[:8]},
            {"path": "game/1.14d/Game.exe", "class": "required", "sources": [],
             "size": len(self.lod_full), "sha256": sha(self.lod_full),
             "md5": hashlib.md5(self.lod_full).hexdigest()},
            {"path": "game/1.14d/reextract-2026-10-15/Game.exe", "class": "required",
             "sources": [], "sha256": sha(self.lod_full)},
            {"path": "game/1.14d/d2data.mpq", "class": "required", "sources": [],
             "sha256": sha(self.data_mpqs["d2data.mpq"])},
            {"path": "game/1.14d/patch_d2.mpq", "class": "superseded", "sources": [],
             "sha256": "0" * 64},
        ]
        reports = [{"path": "game/1.14d/INTAKE_REPORT.json", "stage": "intake",
                    "sources": [], "expect": {"status": "assembled",
                                              "problems#len": 0, "stats.full": 2}},
                   {"path": "game/1.14d/delta-2026-10-15/G2_DELTA_REPORT.json",
                    "stage": "g2", "sources": [], "expect": {"stats.delta_failed": 0}}]
        pins = {"schema": 1, "inputs": inputs, "files": files, "reports": reports}
        for key, fn in overrides.items():
            fn(pins)
        return pins


class RestoreTestCase(unittest.TestCase):
    def setUp(self):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        self._tmp = tempfile.TemporaryDirectory(dir=SCRATCH, prefix="t-")
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        self.priv = self.root / "priv"

    def run_restore(self, fx: Fixture, *extra, pins=None, tomes=True, staging=True):
        pins_path = self.root / f"pins-{len(list(self.root.glob('pins-*')))}.json"
        pins_path.write_text(json.dumps(pins if pins is not None else fx.pins()))
        argv = ["--pack", str(fx.pack), "--priv", str(self.priv),
                "--pins", str(pins_path)]
        if tomes:
            argv += ["--tome-classic", str(fx.classic_path),
                     "--tome-lod", str(fx.lod_path)]
        if staging and "--dry-run" not in extra:
            n = len(list(self.root.glob("run-*")))
            argv += ["--staging", str(self.root / f"run-{n}")]
        argv += list(extra)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = restore.main(argv)
        return rc, buf.getvalue()

    def game_files(self):
        return sorted(p for p in (self.priv / "game").rglob("*") if p.is_file())


class InputTests(RestoreTestCase):
    def test_missing_tomes_exit_3_and_name_each_file(self):
        fx = Fixture(self.root)
        rc, text = self.run_restore(fx, tomes=False)
        self.assertEqual(rc, restore.EXIT_INPUT_MISSING, text)
        self.assertIn("== WHAT TO SUPPLY", text)
        for rel in (intake.TOME_BASE, intake.TOME_LOD):
            self.assertIn(str(fx.pack / rel), text)
        self.assertEqual(text.count("dangling symlink ->"), 4)  # 2 inputs + 2 help
        self.assertIn("--tome-classic", text)
        self.assertIn("--tome-lod", text)
        self.assertFalse(self.priv.exists(), "nothing may be written")

    def test_plain_missing_file_says_copy_not_symlink(self):
        fx = Fixture(self.root)
        (fx.pack / intake.TOME_BASE).unlink()
        rc, text = self.run_restore(fx, tomes=False)
        self.assertEqual(rc, restore.EXIT_INPUT_MISSING)
        self.assertIn("copy the real file there", text)

    def test_dry_run_valid_inputs_writes_nothing(self):
        fx = Fixture(self.root)
        rc, text = self.run_restore(fx, "--dry-run")
        self.assertEqual(rc, restore.EXIT_OK, text)
        self.assertIn("== PLAN (dry-run: nothing written)", text)
        self.assertIn("MISSING      game/1.14b/PC/Game.exe", text)
        self.assertFalse(self.priv.exists())
        self.assertEqual(list(self.root.glob("run-*")), [])

    def test_swapped_tomes_are_named(self):
        fx = Fixture(self.root)
        pins_path = self.root / "pins-swap.json"
        pins_path.write_text(json.dumps(fx.pins()))
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = restore.main(["--pack", str(fx.pack), "--priv", str(self.priv),
                               "--pins", str(pins_path),
                               "--tome-classic", str(fx.lod_path),
                               "--tome-lod", str(fx.classic_path)])
        self.assertEqual(rc, restore.EXIT_INPUT_INVALID, buf.getvalue())
        self.assertIn("swapped --tome-classic/--tome-lod", buf.getvalue())
        self.assertFalse(self.priv.exists())

    def test_pinned_tome_hash_mismatch_is_invalid(self):
        fx = Fixture(self.root)
        pins = fx.pins(bad=lambda p: p["inputs"]["tome_lod"].update(sha256="f" * 64))
        rc, text = self.run_restore(fx, pins=pins)
        self.assertEqual(rc, restore.EXIT_INPUT_INVALID, text)
        self.assertIn("sha256", text)
        self.assertIn("!= pinned " + "f" * 64, text)

    def test_member_size_mismatch_is_invalid(self):
        fx = Fixture(self.root)
        pins = fx.pins(bad=lambda p: p["inputs"]["tome_classic"]["members"]
                       ["Common\\d2data.mpq"].update(size=1))
        rc, text = self.run_restore(fx, pins=pins)
        self.assertEqual(rc, restore.EXIT_INPUT_INVALID)
        self.assertIn("member Common\\d2data.mpq size", text)

    def test_attributes_crc_bad_is_invalid_unless_skipped(self):
        fx = Fixture(self.root, bad_crc=True)
        rc, text = self.run_restore(fx, "--dry-run")
        self.assertEqual(rc, restore.EXIT_INPUT_INVALID, text)
        self.assertIn("(attributes) CRC32 check: 1 BAD", text)
        rc, text = self.run_restore(fx, "--dry-run", "--no-attributes-check")
        self.assertEqual(rc, restore.EXIT_OK, text)

    def test_unpinned_tome_reports_new_pin(self):
        fx = Fixture(self.root)
        rc, text = self.run_restore(fx, "--dry-run")
        self.assertEqual(rc, 0)
        self.assertIn(sha(fx.tome_classic), text)
        self.assertIn("none tracked — record the observed sha256", text)

    def test_staging_inside_priv_or_outside_build_is_refused(self):
        fx = Fixture(self.root)
        self.priv = self.root / "priv"
        for staging in (self.priv / "stage", Path(tempfile.gettempdir()) / "w90-x"):
            buf = io.StringIO()
            pins_path = self.root / "pins-s.json"
            pins_path.write_text(json.dumps(fx.pins()))
            with contextlib.redirect_stdout(buf):
                rc = restore.main(["--pack", str(fx.pack), "--priv", str(self.priv),
                                   "--pins", str(pins_path), "--staging", str(staging),
                                   "--tome-classic", str(fx.classic_path),
                                   "--tome-lod", str(fx.lod_path),
                                   "--no-attributes-check"])
            self.assertEqual(rc, restore.EXIT_USAGE, buf.getvalue())
            self.assertFalse(staging.exists())
        self.assertFalse(self.priv.exists())

    def test_priv_inside_pack_is_refused(self):
        fx = Fixture(self.root)
        self.priv = fx.pack / "priv"
        rc, _text = self.run_restore(fx)
        self.assertEqual(rc, restore.EXIT_USAGE)
        self.assertFalse(self.priv.exists())


class RestoreTests(RestoreTestCase):
    def test_full_restore_layout_modes_and_table(self):
        fx = Fixture(self.root)
        rc, text = self.run_restore(fx, "--no-g2")
        self.assertEqual(rc, restore.EXIT_OK, text)
        p = self.priv
        for rel in ("game/1.14d/Game.exe", "game/1.14d/d2data.mpq",
                    "game/1.14d/d2xvideo.mpq", "game/1.14d/patch_d2.mpq",
                    "game/1.14d/MANIFEST.txt", "game/1.14d/INTAKE_REPORT.json",
                    "game/1.14d/Files/Win32/Uninstall/Uninstall.exe",
                    "game/1.14d/reextract-2026-10-15/patch_d2.mpq",
                    "game/1.14b/PC/Game.exe", "game/1.14b/PC/D2.LNG",
                    "game/1.14b/PC-100x/Storm.dll", "game/1.14b/MAC/Diablo II",
                    "game/1.14b/MAC/Diablo II.app/Contents/MacOS/Diablo II",
                    "manifest.json"):
            self.assertTrue((p / rel).is_file(), rel)
        self.assertFalse((p / "game/1.14b/Common").exists(), "data MPQs stay in 1.14d")
        self.assertEqual((p / "game/1.14d/Game.exe").read_bytes(), fx.lod_full)
        self.assertEqual((p / "game/1.14b/PC/Game.exe").read_bytes(), fx.game_114b)
        self.assertEqual((p / "game/1.14b/PC-100x/Fog.dll").read_bytes(), fx.renamed)
        self.assertIn("content match of game/1.14b/PC-100x/Renamed.dll", text)
        for f in self.game_files() + [p / "manifest.json"]:
            self.assertEqual(stat.S_IMODE(f.stat().st_mode), 0o444, f)
        # the two 1.14d paths share bytes (hard links, one inode)
        self.assertEqual((p / "game/1.14d/patch_d2.mpq").stat().st_ino,
                         (p / "game/1.14d/reextract-2026-10-15/patch_d2.mpq").stat().st_ino)
        for row in ("OK           game/1.14b/PC/Game.exe",
                    "OK           game/1.14b/MAC/Diablo II",
                    "OK           game/1.14d/Game.exe",
                    "SUPERSEDED   game/1.14d/patch_d2.mpq",
                    "SKIPPED      game/1.14d/delta-2026-10-15/G2_DELTA_REPORT.json",
                    "OK           game/1.14d/INTAKE_REPORT.json"):
            self.assertIn(row, text)
        self.assertIn("== EXIT 0 (OK)", text)
        man = json.loads((p / "manifest.json").read_text())
        paths = {f["path"] for f in man["files"]}
        self.assertIn("game/1.14b/PC/Game.exe", paths)
        self.assertEqual(len(paths), len(self.game_files()))
        reports = list((p / "restore-reports").glob("*.json"))
        self.assertEqual(len(reports), 1)
        self.assertEqual(json.loads(reports[0].read_text())["exit"], 0)
        # tomes came from --tome-*: a persistent pack view for run_boot.py
        view = p / "pack-view" / intake.TOME_LOD
        self.assertTrue(view.is_symlink())
        self.assertEqual(view.resolve(), fx.lod_path.resolve())
        # staging removed on success; run log kept
        self.assertFalse((self.root / "run-0" / "stage").exists())
        self.assertTrue((self.root / "run-0" / "intake.log").is_file())

    def test_tomes_in_pack_need_no_flags_or_pack_view(self):
        fx = Fixture(self.root, tomes_in_pack=True)
        rc, text = self.run_restore(fx, "--no-g2", tomes=False)
        self.assertEqual(rc, restore.EXIT_OK, text)
        self.assertFalse((self.priv / "pack-view").exists())

    def test_rerun_is_idempotent(self):
        fx = Fixture(self.root)
        rc, _ = self.run_restore(fx, "--no-g2")
        self.assertEqual(rc, 0)
        before = {f: (f.stat().st_ino, f.stat().st_mtime_ns) for f in self.game_files()}
        rc, text = self.run_restore(fx, "--no-g2")
        self.assertEqual(rc, 0, text)
        after = {f: (f.stat().st_ino, f.stat().st_mtime_ns) for f in self.game_files()}
        self.assertEqual(before, after)
        self.assertNotIn("INSTALLED", text.split("== INSTALL ")[1].splitlines()[0])
        self.assertIn("manifest   PRESENT-IDENTICAL", text)

    def test_existing_identical_file_is_kept(self):
        fx = Fixture(self.root)
        exe = self.priv / "game/1.14b/PC/Game.exe"   # e.g. restored by another lane
        exe.parent.mkdir(parents=True)
        exe.write_bytes(fx.game_114b)
        ino = exe.stat().st_ino
        rc, text = self.run_restore(fx, "--no-g2")
        self.assertEqual(rc, 0, text)
        self.assertEqual(exe.stat().st_ino, ino)
        self.assertIn("PRESENT-IDENTICAL", text)

    def test_differing_unpinned_file_is_a_conflict_not_overwritten(self):
        fx = Fixture(self.root)
        man = self.priv / "game/1.14d/MANIFEST.txt"
        man.parent.mkdir(parents=True)
        man.write_text("someone else's manifest\n")
        rc, text = self.run_restore(fx, "--no-g2")
        self.assertEqual(rc, restore.EXIT_CONFLICT, text)
        self.assertEqual(man.read_text(), "someone else's manifest\n")
        self.assertIn("CONFLICT   game/1.14d/MANIFEST.txt", text)
        self.assertTrue((self.priv / "game/1.14d/Game.exe").is_file(), "rest installed")
        self.assertIn("staging kept:", text)

    def test_differing_pinned_file_fails_verify_and_is_untouched(self):
        fx = Fixture(self.root)
        exe = self.priv / "game/1.14b/PC/Game.exe"
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b"not the pinned image")
        rc, text = self.run_restore(fx, "--no-g2")
        self.assertEqual(rc, restore.EXIT_VERIFY_FAILED, text)
        self.assertEqual(exe.read_bytes(), b"not the pinned image")
        self.assertIn("MISMATCH     game/1.14b/PC/Game.exe", text)

    def test_pin_mismatch_in_produced_file_exit_7(self):
        fx = Fixture(self.root)
        pins = fx.pins(bad=lambda p: p["files"][0].update(sha256="e" * 64))
        rc, text = self.run_restore(fx, "--no-g2", pins=pins)
        self.assertEqual(rc, restore.EXIT_VERIFY_FAILED)
        self.assertIn("MISMATCH     game/1.14b/PC/Game.exe", text)

    def test_report_check_mismatch_exit_7(self):
        fx = Fixture(self.root)
        pins = fx.pins(bad=lambda p: p["reports"][0]["expect"].update(
            {"stats.full": 999}))
        rc, text = self.run_restore(fx, "--no-g2", pins=pins)
        self.assertEqual(rc, restore.EXIT_VERIFY_FAILED)
        self.assertIn("stats.full=2 (pinned 999)", text)

    def test_g2_failure_is_reported_and_other_stages_install(self):
        # g2_delta.py hash-pins the REAL patchers; the synthetic ones fail
        # its P1 check, which must surface as a failed stage (exit 5).
        fx = Fixture(self.root)
        rc, text = self.run_restore(fx)
        self.assertEqual(rc, restore.EXIT_STAGE_FAILED, text)
        self.assertRegex(text, r"FAILED\s+g2 rc=1")
        self.assertIn("MISSING      game/1.14d/delta-2026-10-15/G2_DELTA_REPORT.json", text)
        self.assertTrue((self.priv / "game/1.14d/Game.exe").is_file())
        self.assertFalse((self.priv / "game/1.14d/delta-2026-10-15").exists())

    def test_verify_only(self):
        fx = Fixture(self.root)
        self.run_restore(fx, "--no-g2")
        pins_path = self.root / "pins-v.json"
        pins = fx.pins()
        pins["reports"] = pins["reports"][:1]
        pins_path.write_text(json.dumps(pins))
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = restore.main(["--verify-only", "--priv", str(self.priv),
                               "--pins", str(pins_path)])
        self.assertEqual(rc, 0, buf.getvalue())


class PinTableTests(unittest.TestCase):
    """Every built-in pin must be quoted from a tracked file it cites."""

    @staticmethod
    def corpus(rel: str) -> str:
        path = REPO / rel
        text = path.read_text(encoding="utf-8", errors="replace")
        if rel.endswith(".py"):   # join implicitly concatenated literals
            text += "\n".join(n.value for n in ast.walk(ast.parse(text))
                              if isinstance(n, ast.Constant) and isinstance(n.value, str))
        return text

    def values(self, spec: dict):
        for key in ("sha256", "sha256_prefix", "md5", "sha1"):
            if key in spec:
                yield key, spec[key]
        if "size" in spec:
            yield "size", spec["size"]

    def assert_cited(self, what, value, sources):
        tracked = [s for s in sources if not s.startswith("ghidra-mcp:")]
        for s in tracked:
            self.assertTrue((REPO / s).is_file(), f"{what}: cited source {s} missing")
        if isinstance(value, int):
            forms = {str(value), f"{value:,}"}
        else:
            forms = {value}
        hit = any(f in self.corpus(s) for s in tracked for f in forms)
        if not hit:
            self.assertTrue(any(s.startswith("ghidra-mcp:") for s in sources),
                            f"{what}={value} not found in {tracked}")

    def test_file_pins_are_cited(self):
        pins = restore.default_pins()
        for pin in pins["files"]:
            self.assertIn(pin["class"], ("required", "superseded", "info"))
            self.assertTrue(pin["sources"], pin["path"])
            for key, value in self.values(pin):
                self.assert_cited(f"{pin['path']} {key}", value, pin["sources"])

    def test_input_and_member_pins_are_cited(self):
        for name, spec in restore.default_pins()["inputs"].items():
            for key, value in self.values(spec):
                self.assert_cited(f"{name} {key}", value, spec["sources"])
            for member, want in spec.get("members", {}).items():
                for key, value in self.values(want):
                    self.assert_cited(f"{name}:{member} {key}", value, spec["sources"])

    def test_report_check_values_are_cited(self):
        for spec in restore.default_pins()["reports"]:
            expects = spec["expect"] if isinstance(spec["expect"], dict) \
                else {"count": spec["expect"]}
            for key, value in expects.items():
                if isinstance(value, int) and value >= 10:
                    self.assert_cited(f"{spec['path']} {key}", value, spec["sources"])

    def test_bnupdate_full_hash_extends_a_tracked_prefix(self):
        for pin in restore.default_pins()["files"]:
            if "sha256" in pin and "sha256_prefix" in pin:
                self.assertTrue(pin["sha256"].startswith(pin["sha256_prefix"]))

    def test_retail_game_exe_pins_match_the_host(self):
        # The host stamps Game.exe's time itself (apple_retail_time.h) and
        # must pin the same digest and FILETIME as the install tool.
        header = (REPO / "platform/apple/apple_retail_time.h").read_text()
        self.assertIn(restore._GAME_114D, header)
        self.assertIn(f"0x{restore._RETAIL_114D_FILETIMES['Game.exe']:016X}", header)

    def test_cd_file_and_input_pins_are_cited(self):
        pins = restore.cd_pins()
        self.assertEqual(pins["mode"], "cd")
        for pin in pins["files"]:
            self.assertEqual(pin["class"], "required")
            self.assertTrue(pin["sources"], pin["path"])
            self.assertTrue(pin.get("provenance"), pin["path"])
            for key, value in self.values(pin):
                self.assert_cited(f"cd:{pin['path']} {key}", value, pin["sources"])
        for name, spec in pins["inputs"].items():
            self.assertTrue(spec["sources"], name)
            for key, value in self.values(spec):
                self.assert_cited(f"cd-input:{name} {key}", value, spec["sources"])

    def test_cd_list_pins_json(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = restore.main(["--cd", "--list-pins"])
        self.assertEqual(rc, restore.EXIT_OK)
        doc = json.loads(buf.getvalue())
        self.assertEqual(doc["mode"], "cd")
        self.assertEqual(len(doc["files"]), 20)
        provs = {f["provenance"] for f in doc["files"]}
        self.assertIn("CD-EXACT-MATCH", provs)
        self.assertIn("CD-VARIANT", provs)
        self.assertIn("RECOVERED-FROM-CD/PINNED-MATCH", provs)
        self.assertIn("CD-PATCH-ASSEMBLED", provs)
        self.assertIn("PATCHER-DERIVED", provs)

    def test_layout_constants_match_consumers(self):
        # run_boot.py / mac_twin.py / scratch_114d_sandbox.py read these paths
        boot = (REPO / "tools/recomp/run_boot.py").read_text()
        self.assertIn('"priv/game/1.14b/PC/Game.exe"', boot)
        self.assertIn('"priv/game/1.14d"', boot)
        twin = (REPO / "tools/recomp/mac_twin.py").read_text()
        self.assertIn('"MAC", "Diablo II"', twin)
        sandbox = (REPO / "tools/fleet/scratch_114d_sandbox.py").read_text()
        self.assertIn(restore.REEXTRACT, sandbox)
        self.assertIn(restore.DELTA, sandbox)
        pinned = {p["path"] for p in restore.default_pins()["files"]}
        for name in intake.BASE_MPQS + intake.LOD_MPQS:   # run_boot INSTALL_BASE_FILES
            self.assertIn(f"game/1.14d/{name}", pinned)

    def test_no_hex_blobs_or_archive_magic_in_sources(self):
        for f in (HERE / "restore_game_data.py", Path(__file__)):
            raw = f.read_bytes()
            self.assertNotIn(b"MPQ\x1a", raw)
            self.assertIsNone(re.search(rb"[0-9a-f]{65,}", raw), f)


class FileTimeTests(unittest.TestCase):
    """The last-write times the 1.14d patcher stamps on what it installs.
    The game reports Game.exe's date to Battle.net (docs/platform/BATTLENET.md)."""
    GAME = restore._RETAIL_114D_FILETIMES["Game.exe"]

    def test_game_exe_time_is_the_public_build_time(self):
        # 0x01D1BB6EF7C416A0, the PatchHeader.filetime of Game.exe in
        # LODPatch_114d.exe: 2016-05-31 19:02:24.807491 UTC.
        ns = restore.filetime_to_ns(self.GAME)
        utc = datetime.datetime.fromtimestamp(ns / 1e9, datetime.timezone.utc)
        self.assertEqual(utc.strftime("%Y-%m-%d %H:%M:%S"), "2016-05-31 19:02:24")
        self.assertEqual(utc.microsecond, 807491)
        self.assertEqual(restore.filetime_to_ns(restore._FILETIME_UNIX_EPOCH), 0)

    def test_every_patched_loose_file_has_a_time(self):
        pinned = {name for name, size, sha, extra, sources, note
                  in restore._CD_LOOSE_114D if name != "Patch.txt"}
        self.assertEqual(set(restore._RETAIL_114D_FILETIMES), pinned)
        for pin in restore.cd_pins()["files"]:
            if pin["path"].startswith(restore.D14D + "/"):
                self.assertEqual(pin.get("mtime_filetime"),
                                 restore._RETAIL_114D_FILETIMES.get(
                                     pin["path"].rsplit("/", 1)[1]))

    def test_set_filetime_breaks_a_hard_link_and_leaves_the_other_alone(self):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=SCRATCH) as d:
            backup, installed = Path(d) / "backup", Path(d) / "installed"
            backup.write_bytes(b"retail bytes")
            os.link(backup, installed)
            restore.set_filetime(installed, self.GAME)
            self.assertTrue(restore.filetime_matches(installed, self.GAME))
            self.assertFalse(restore.filetime_matches(backup, self.GAME))
            self.assertEqual(installed.read_bytes(), b"retail bytes")
            self.assertEqual(backup.stat().st_nlink, 1)
            self.assertEqual(installed.stat().st_nlink, 1)
            # A file of its own is stamped in place, keeping its inode.
            ino = backup.stat().st_ino
            restore.set_filetime(backup, self.GAME)
            self.assertEqual(backup.stat().st_ino, ino)
            self.assertTrue(restore.filetime_matches(backup, self.GAME))
        self.assertFalse(restore.filetime_matches(SCRATCH / "not-there", self.GAME))


class CdFixture:
    """Synthetic retail-CD tree + recovered dir + 1.14d patchers for --cd tests."""

    def __init__(self, root: Path, *, with_recovered_patch=True):
        self.root = root
        self.cd_dir = root / "cd"
        self.rec_dir = root / "recovered"
        self.pack = root / "pack"
        self.delta_src = b"synthetic-cd-base-data-1234567890"
        self.delta_res = b"synthetic-cd-base-PATCHED"
        self.full_member = b"synthetic full 1.14d member"
        self.case_member = b"synthetic case-dedupe member"
        self.d2_lng = b"synthetic D2.LNG locale payload"
        self.cd_mpqs = {}
        for name, cd_rel, _sz, _sha, _prov, _srcs, _note in restore._CD_DATA_MPQS:
            entries = [(f"data\\{name}.txt", f"synthetic cd {name}".encode())]
            if name == "d2data.mpq":
                entries.append(("data\\global\\delta.txt", self.delta_src))
            blob = mpq.build_mpq(entries)
            self.cd_mpqs[name] = (cd_rel, blob)
            self._write(self.cd_dir / cd_rel, blob)
        self._write(self.rec_dir / "D2.LNG", self.d2_lng)

        # Build a real bsdelta payload: copy 18 bytes ("synthetic-cd-base-"), lit "PATCHED"
        ctrl = struct.pack("<HB", 0x4000 | 18, 0) + struct.pack("<H", 7) + b"PATCHED"
        delta_prog = struct.pack("<II", len(ctrl), 0) + ctrl
        delta_wrapped = struct.pack(
            "<HHIIIQ", 24, 0x0004,
            zlib.crc32(self.delta_src) & 0xFFFFFFFF,
            len(self.delta_src), len(self.delta_res), 0) + delta_prog

        def wrap_full(data: bytes) -> bytes:
            return struct.pack("<HHIIIQ", 24, 0x0104, 0, 0, len(data), 0) + data

        self.loose = {
            "Game.exe": b"LoD 1.14d Game.exe synthetic",
            "BNUpdate.exe": b"LoD BNUpdate synthetic",
            "Patch.txt": b"LoD Patch.txt synthetic",
            "binkw32.dll": b"LoD binkw32 synthetic",
        }
        cl_members = [
            ("patch.lst",
             b"data\\global\\chars\\AI\\HD\\AIHDBHMNUHTH.dcc;AIHDBHMNUHTH.dcc;0x0\r\n"
             b"data\\global\\full.txt;full.txt;0x0\r\n"
             b"data\\GLOBAL\\Case.txt;case.txt;0x0\r\n"
             b"Game.exe;Game.exe\r\n"
             b"binkw32.dll;binkw32.dll\r\n*\r\n"),
            ("prepatch.lst", b"extract BNUpdate.exe\r\nextract Patch.txt\r\n"),
            ("AIHDBHMNUHTH.dcc",
             wrap_full(b"\x74\x06\x01" + b"\x00" * 20)),
            ("full.txt", wrap_full(self.full_member)),
            ("case.txt", wrap_full(self.case_member)),
            ("Game.exe", wrap_full(b"classic 1.14d Game.exe synthetic")),
            ("binkw32.dll", wrap_full(self.loose["binkw32.dll"])),
            ("BNUpdate.exe", b"classic BNUpdate synthetic"),
            ("Patch.txt", b"classic Patch.txt synthetic"),
        ]
        lod_members = [
            ("patch.lst",
             b"data\\global\\full.txt;full.txt;0x0\r\n"
             b"data\\global\\delta.txt;delta.txt;0x0\r\n"
             b"data\\GLOBAL\\Case.txt;case.txt;0x0\r\n"
             b"Game.exe;Game.exe\r\n"
             b"binkw32.dll;binkw32.dll\r\n*\r\n"),
            ("prepatch.lst", b"extract BNUpdate.exe\r\nextract Patch.txt\r\n"),
            ("full.txt", wrap_full(self.full_member)),
            ("delta.txt", delta_wrapped),
            ("case.txt", wrap_full(self.case_member)),
            ("Game.exe", wrap_full(self.loose["Game.exe"])),
            ("binkw32.dll", wrap_full(self.loose["binkw32.dll"])),
            ("BNUpdate.exe", self.loose["BNUpdate.exe"]),
            ("Patch.txt", self.loose["Patch.txt"]),
        ]
        self.patchers = {
            "classic": mpq.build_mpq(cl_members),
            "LoD": mpq.build_mpq(lod_members),
        }
        self._write(self.pack / intake.PATCH_D2, self.patchers["classic"])
        self._write(self.pack / intake.PATCH_LOD, self.patchers["LoD"])

        # Expected deterministic assembled patch_d2.mpq (deduplicated, sorted)
        self.expected_patch_members = sorted([
            ("data\\GLOBAL\\Case.txt", self.case_member),
            ("data\\global\\delta.txt", self.delta_res),
            ("data\\global\\full.txt", self.full_member),
        ])
        self.patch_d2 = mpq.build_mpq(self.expected_patch_members)
        self.recovered_patch_path = self.rec_dir / "patch_d2-1.14d/patch_d2.mpq"
        if with_recovered_patch:
            self._write(self.recovered_patch_path, self.patch_d2)

    @staticmethod
    def _write(path: Path, data: bytes) -> Path:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def pins(self, **overrides) -> dict:
        inputs = {}
        files = []
        for name, cd_rel, _sz, _sha, prov, _srcs, note in restore._CD_DATA_MPQS:
            blob = self.cd_mpqs[name][1]
            inputs[f"cd_{name[:-4]}"] = {
                "kind": "cd_mpq", "name": name, "cd_rel": cd_rel,
                "label": f"CD data MPQ {name}", "supply": cd_rel,
                "size": len(blob), "sha256": sha(blob), "provenance": prov,
                "sources": [], "note": note,
            }
            files.append({
                "path": f"game/1.14d/{name}", "class": "required",
                "sources": [], "provenance": prov, "note": note,
                "size": len(blob), "sha256": sha(blob),
            })
        inputs["d2_lng"] = {
            "kind": "recovered", "name": "D2.LNG", "rel": "D2.LNG",
            "label": "recovered D2.LNG", "supply": "D2.LNG",
            "size": len(self.d2_lng), "sha256": sha(self.d2_lng),
            "provenance": "RECOVERED-FROM-CD/PINNED-MATCH", "sources": [],
        }
        files.append({
            "path": "game/1.14d/D2.LNG", "class": "required", "sources": [],
            "provenance": "RECOVERED-FROM-CD/PINNED-MATCH",
            "size": len(self.d2_lng), "sha256": sha(self.d2_lng),
        })
        inputs["patch_classic"] = {
            "kind": "pack", "rel": intake.PATCH_D2, "flag": None,
            "label": "classic 1.14d patcher", "supply": "D2Patch_114d.exe",
            "size": len(self.patchers["classic"]),
            "sha256": sha(self.patchers["classic"]),
            "provenance": "PATCHER-PINNED", "sources": [],
        }
        inputs["patch_lod"] = {
            "kind": "pack", "rel": intake.PATCH_LOD, "flag": None,
            "label": "LoD 1.14d patcher", "supply": "LODPatch_114d.exe",
            "size": len(self.patchers["LoD"]),
            "sha256": sha(self.patchers["LoD"]),
            "provenance": "PATCHER-PINNED", "sources": [],
        }
        inputs["recovered_patch_d2"] = {
            "kind": "recovered_optional", "name": "patch_d2.mpq",
            "rel": "patch_d2-1.14d/patch_d2.mpq",
            "label": "pre-assembled 1.14d patch_d2.mpq (optional)",
            "supply": "patch_d2.mpq",
            "size": len(self.patch_d2), "sha256": sha(self.patch_d2),
            "provenance": "CD-PATCH-ASSEMBLED", "sources": [],
        }
        files.append({
            "path": "game/1.14d/patch_d2.mpq", "class": "required", "sources": [],
            "provenance": "CD-PATCH-ASSEMBLED",
            "size": len(self.patch_d2), "sha256": sha(self.patch_d2),
        })
        for name, data in sorted(self.loose.items()):
            files.append({
                "path": f"game/1.14d/{name}", "class": "required", "sources": [],
                "provenance": "PATCHER-DERIVED",
                "size": len(data), "sha256": sha(data),
            })
        pins = {"schema": 1, "mode": "cd", "inputs": inputs, "files": files, "reports": []}
        for _k, fn in overrides.items():
            fn(pins)
        return pins


class CdModeTests(RestoreTestCase):
    def run_cd(self, fx: CdFixture, *extra, pins=None, staging=True):
        pins_path = self.root / f"cd-pins-{len(list(self.root.glob('cd-pins-*')))}.json"
        pins_path.write_text(json.dumps(pins if pins is not None else fx.pins()))
        argv = ["--cd", "--pack", str(fx.pack), "--cd-dir", str(fx.cd_dir),
                "--recovered-dir", str(fx.rec_dir), "--priv", str(self.priv),
                "--pins", str(pins_path)]
        if staging and "--dry-run" not in extra and "--verify-only" not in extra:
            n = len(list(self.root.glob("cd-run-*")))
            argv += ["--staging", str(self.root / f"cd-run-{n}")]
        argv += list(extra)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = restore.main(argv)
        return rc, buf.getvalue()

    def test_cd_missing_input_exit_3(self):
        fx = CdFixture(self.root)
        (fx.cd_dir / "install/D2DATA.MPQ").unlink()
        (fx.rec_dir / "D2.LNG").unlink()
        rc, text = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_INPUT_MISSING, text)
        self.assertIn("== WHAT TO SUPPLY (--cd mode)", text)
        self.assertIn("CD data MPQ d2data.mpq", text)
        self.assertIn("recovered D2.LNG", text)
        self.assertFalse(self.priv.exists())

    def test_cd_invalid_hash_and_bad_magic_exit_4(self):
        fx = CdFixture(self.root)
        (fx.cd_dir / "lod/D2EXP.MPQ").write_bytes(b"not an mpq at all")
        rc, text = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_INPUT_INVALID, text)
        self.assertIn("missing MPQ archive header signature", text)
        self.assertIn("CD-VARIANT", text)
        self.assertFalse(self.priv.exists())

    def test_cd_invalid_recovered_patch_exit_4(self):
        fx = CdFixture(self.root, with_recovered_patch=True)
        fx.recovered_patch_path.write_bytes(b"corrupt patch archive")
        rc, text = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_INPUT_INVALID, text)
        self.assertIn("pre-assembled 1.14d patch_d2.mpq", text)
        self.assertFalse(self.priv.exists())

    def test_cd_dry_run_writes_nothing_and_labels_variants(self):
        fx = CdFixture(self.root)
        rc, text = self.run_cd(fx, "--dry-run")
        self.assertEqual(rc, restore.EXIT_OK, text)
        self.assertIn("== PLAN (--cd dry-run: nothing written)", text)
        self.assertIn("CD-VARIANT: d2exp.mpq, d2sfx.mpq, d2music.mpq", text)
        self.assertIn("[CD-VARIANT]", text)
        self.assertIn("[CD-EXACT-MATCH]", text)
        self.assertFalse(self.priv.exists())

    def test_cd_restore_reuses_recovered_patch_with_symlinks(self):
        fx = CdFixture(self.root, with_recovered_patch=True)
        rc, text = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_OK, text)
        self.assertIn("REUSED     cd_patch", text)
        d14 = self.priv / "game/1.14d"
        for name, cd_rel, *_ in restore._CD_DATA_MPQS:
            p = d14 / name
            self.assertTrue(p.is_symlink(), name)
            self.assertEqual(p.resolve(), (fx.cd_dir / cd_rel).resolve())
        self.assertTrue((d14 / "D2.LNG").is_symlink())
        self.assertTrue((d14 / "patch_d2.mpq").is_symlink())
        self.assertEqual((d14 / "patch_d2.mpq").resolve(),
                         fx.recovered_patch_path.resolve())
        for name, want in fx.loose.items():
            p = d14 / name
            self.assertTrue(p.is_file() and not p.is_symlink(), name)
            self.assertEqual(p.read_bytes(), want)
            self.assertEqual(stat.S_IMODE(p.stat().st_mode), 0o444)
        man = json.loads((self.priv / "manifest.json").read_text())
        by_path = {f["path"]: f for f in man["files"]}
        self.assertEqual(by_path["game/1.14d/d2exp.mpq"]["provenance"], "CD-VARIANT")
        self.assertEqual(by_path["game/1.14d/d2data.mpq"]["provenance"], "CD-EXACT-MATCH")
        self.assertIn("symlink_target", by_path["game/1.14d/d2exp.mpq"])
        self.assertEqual(by_path["game/1.14d/patch_d2.mpq"]["provenance"], "CD-PATCH-ASSEMBLED")
        self.assertEqual(by_path["game/1.14d/Game.exe"]["provenance"], "PATCHER-DERIVED")

    def test_cd_restore_assembles_patch_on_the_fly_with_delta(self):
        fx = CdFixture(self.root, with_recovered_patch=False)
        rc, text = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_OK, text)
        self.assertIn("OPTIONAL-ABSENT", text)
        self.assertIn("OK         cd_patch", text)
        pd2_path = self.priv / "game/1.14d/patch_d2.mpq"
        self.assertTrue(pd2_path.is_file() and not pd2_path.is_symlink())
        self.assertEqual(stat.S_IMODE(pd2_path.stat().st_mode), 0o444)
        # Verify the real LoD bsdelta delta + exclusion of Classic 1-dir stubs
        arch = mpq.MpqArchive(pd2_path.read_bytes(), "assembled")
        self.assertEqual(arch.read("data\\global\\delta.txt"), fx.delta_res)
        self.assertEqual(arch.read("data\\global\\full.txt"), fx.full_member)
        self.assertEqual(arch.read("data\\GLOBAL\\Case.txt"), fx.case_member)
        with self.assertRaises(mpq.MpqError):
            arch.read("data\\global\\chars\\AI\\HD\\AIHDBHMNUHTH.dcc")
        self.assertEqual(len(arch.blocks), 4)  # 3 LoD members + (listfile)

    def test_cd_rerun_idempotent_and_preserves_existing_loose(self):
        fx = CdFixture(self.root, with_recovered_patch=True)
        exe = self.priv / "game/1.14d/Game.exe"
        exe.parent.mkdir(parents=True)
        exe.write_bytes(fx.loose["Game.exe"])
        ino = exe.stat().st_ino
        rc, text = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_OK, text)
        self.assertEqual(exe.stat().st_ino, ino)
        self.assertIn("PRESENT-IDENTICAL", text)
        rc2, text2 = self.run_cd(fx)
        self.assertEqual(rc2, restore.EXIT_OK, text2)
        self.assertNotIn("INSTALLED", text2.split("== INSTALL ")[1].splitlines()[0])
        self.assertIn("manifest   PRESENT-IDENTICAL", text2)

    def test_cd_restore_stamps_the_patcher_file_times(self):
        fx = CdFixture(self.root, with_recovered_patch=True)
        game = restore._RETAIL_114D_FILETIMES["Game.exe"]

        def stamp(pins):
            for pin in pins["files"]:
                if pin["path"] == "game/1.14d/Game.exe":
                    pin["mtime_filetime"] = game
        rc, text = self.run_cd(fx, pins=fx.pins(stamp=stamp))
        self.assertEqual(rc, restore.EXIT_OK, text)
        exe = self.priv / "game/1.14d/Game.exe"
        self.assertTrue(restore.filetime_matches(exe, game))
        self.assertIn("TIME       game/1.14d/Game.exe: set to the patcher's time", text)
        # A rerun with the time already right says nothing about it.
        rc_r, text_r = self.run_cd(fx, pins=fx.pins(stamp=stamp))
        self.assertEqual(rc_r, restore.EXIT_OK, text_r)
        self.assertNotIn("TIME       ", text_r)
        self.assertTrue(restore.filetime_matches(exe, game))
        # An installed copy that lost the time (a copy that did not keep it)
        # is stamped again on the next run; nothing else changes.
        os.utime(exe, ns=(1_600_000_000_000_000_000,) * 2)
        rc2, text2 = self.run_cd(fx, pins=fx.pins(stamp=stamp))
        self.assertEqual(rc2, restore.EXIT_OK, text2)
        self.assertTrue(restore.filetime_matches(exe, game))
        self.assertIn("TIME       game/1.14d/Game.exe: set to the patcher's time", text2)
        # A pin without a time leaves the file's time alone.
        os.utime(exe, ns=(1_600_000_000_000_000_000,) * 2)
        rc_plain, _ = self.run_cd(fx, pins=fx.pins())
        self.assertEqual(rc_plain, restore.EXIT_OK)
        self.assertFalse(restore.filetime_matches(exe, game))
        # verify-only names a differing time and touches nothing.
        restore.set_filetime(exe, game)
        os.utime(exe, ns=(1_500_000_000_000_000_000,) * 2)
        rc3, text3 = self.run_cd(fx, "--verify-only", pins=fx.pins(stamp=stamp))
        self.assertEqual(rc3, restore.EXIT_OK, text3)
        self.assertIn("last-write time differs from the patcher's", text3)
        self.assertEqual(exe.stat().st_mtime_ns, 1_500_000_000_000_000_000)

    def test_cd_conflict_preserves_differing_file(self):
        fx = CdFixture(self.root, with_recovered_patch=True)
        exe = self.priv / "game/1.14d/Game.exe"
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b"different existing binary")
        rc, text = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_VERIFY_FAILED, text)
        self.assertEqual(exe.read_bytes(), b"different existing binary")
        self.assertIn("CONFLICT   game/1.14d/Game.exe", text)
        self.assertIn("MISMATCH     game/1.14d/Game.exe", text)

    def test_cd_verify_only(self):
        fx = CdFixture(self.root, with_recovered_patch=True)
        rc, _ = self.run_cd(fx)
        self.assertEqual(rc, restore.EXIT_OK)
        rc_v, text_v = self.run_cd(fx, "--verify-only")
        self.assertEqual(rc_v, restore.EXIT_OK, text_v)
        self.assertIn("[CD-VARIANT]", text_v)
        (self.priv / "game/1.14d/D2.LNG").unlink()
        rc_miss, text_miss = self.run_cd(fx, "--verify-only")
        self.assertEqual(rc_miss, restore.EXIT_VERIFY_FAILED, text_miss)
        self.assertIn("MISSING      game/1.14d/D2.LNG", text_miss)

    def test_cd_usage_errors(self):
        fx = CdFixture(self.root)
        rc, text = self.run_cd(fx, "--tome-classic", str(self.root / "x"))
        self.assertEqual(rc, restore.EXIT_USAGE, text)
        self.priv = fx.cd_dir / "priv"
        rc2, _ = self.run_cd(fx)
        self.assertEqual(rc2, restore.EXIT_USAGE)
        self.priv = fx.rec_dir / "priv"
        rc3, _ = self.run_cd(fx)
        self.assertEqual(rc3, restore.EXIT_USAGE)


class RealPackDryRunTest(unittest.TestCase):
    """Read-only: the real pack (if present) in its current state."""

    def test_real_pack_reports_missing_tomes(self):
        pack = restore.DEFAULT_PACK
        if not pack.is_dir():
            self.skipTest("real installer pack not on this machine")
        if all((pack / rel).is_file() for rel in (intake.TOME_BASE, intake.TOME_LOD)):
            self.skipTest("tomes present: the real dry-run would hash ~2 GB")
        SCRATCH.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=SCRATCH) as tmp:
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = restore.main(["--dry-run", "--priv", str(Path(tmp) / "priv")])
            text = buf.getvalue()
        self.assertEqual(rc, restore.EXIT_INPUT_MISSING, text)
        self.assertIn(str(pack / intake.TOME_BASE), text)
        self.assertIn(str(pack / intake.TOME_LOD), text)


if __name__ == "__main__":
    unittest.main(verbosity=2)
