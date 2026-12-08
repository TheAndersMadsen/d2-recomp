#!/usr/bin/env python3
"""tests/w95/cdkey_test.py — the CD-key file codec and installer (wave 95, lane w95-cdkey).

Python only, synthetic strings, no game file needed:

  * the codec round-trips payloads of every block count the game's loop can
    reach (1, 2, 8, 9, 16, 17 blocks) and agrees with the trailer rules;
  * what the game's decoder refuses is refused, with the game's own reasons;
  * the key shape and alphabet (24 characters, no letter Y);
  * the installer writes exactly font/font.gid and
    data/global/chars/am/cof/amblxbow.cof (and font/font.clh on request)
    with mode 0600, creating directories, never printing a key;
  * show masks, verify compares, enable-direct writes D2.ini once.

Against the game itself (skipped unless the player's Game.exe 1.14d is at
priv/game/1.14d/Game.exe and D2R_CDKEY_VENV names a Python that has Unicorn,
e.g. build/<round>/venv/bin/python): tools/bnet/verify_cdkey_x86.py runs the
retail x86 decoder and encoder beside this module and must report 0 failed.
The recompiled-game proof (tools/bnet/verify_cdkey_lifted.py) needs the
lifted library and a boot; it is not part of this test.

Run:  python3 tests/w95/cdkey_test.py
      D2R_CDKEY_VENV=build/<round>/venv/bin/python python3 tests/w95/cdkey_test.py
"""

from __future__ import annotations

import hashlib
import io
import json
import os
import random
import stat
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "tools"))
sys.path.insert(0, str(REPO_ROOT / "tools" / "bnet"))

import cdkey  # noqa: E402
import mpq  # noqa: E402

CDKEY_PY = REPO_ROOT / "tools" / "bnet" / "cdkey.py"
X86_VERIFY = REPO_ROOT / "tools" / "bnet" / "verify_cdkey_x86.py"
GAME_114D = REPO_ROOT / "priv" / "game" / "1.14d" / "Game.exe"

SYNTHETIC_CLASSIC = "X82294NK8BCFG8FN"      # passes the 16-character check
SYNTHETIC_EXPANSION = "7BKKT2EDCXG7W9WWR88W686RG7"
SYNTHETIC_OWNER = "Synthetic Owner"


def _key(length: int, seed: int) -> str:
    return cdkey.synthetic_key(length, random.Random(seed))


class CodecTests(unittest.TestCase):
    def test_table_shape(self):
        t = cdkey.build_table()
        self.assertEqual(len(t), cdkey.TABLE_LEN)
        self.assertEqual(t[-1], 0)
        self.assertNotIn(0, t[:-1])

    def test_size_rule(self):
        self.assertEqual(cdkey.size_for(1), 72)
        self.assertEqual(cdkey.size_for(63), 72)
        self.assertEqual(cdkey.size_for(64), 72)
        self.assertEqual(cdkey.size_for(65), 136)
        self.assertEqual(cdkey.size_for(1088), 1096)
        with self.assertRaises(ValueError):
            cdkey.size_for(0)

    def test_file_layout(self):
        for n in (1, 2, 17, 64, 65, 1088):
            data = cdkey.encode(b"x" * n, cdkey.build_table())
            self.assertEqual(len(data), cdkey.size_for(n))
            self.assertEqual((len(data) - 8) % 64, 0)
            trailer = data[-8:]
            self.assertEqual(trailer[4], 0)
            self.assertEqual(trailer[6:8], b"\0\0")
            self.assertEqual(trailer[5], n % 64 or 64)

    def test_round_trip_every_block_branch(self):
        # blocks 0, 8, 16 use the cipher; 0 and 16 also feed the hash
        lengths = [1, 2, 16, 17, 26, 27, 63, 64, 65, 127, 128, 511, 512, 513,
                   1023, 1024, 1025, 1087, 1088]
        for n in lengths:
            payload = bytes((i * 37 + n) & 0xFF for i in range(n - 1)) + b"\0"
            if n > 127:
                payload = b"k" * 16 + b"\0" + bytes(n - 17)     # NUL inside 128 bytes
            data = cdkey.encode(payload, cdkey.build_table())
            self.assertEqual(cdkey.decode(data), payload, f"payload of {n} bytes")

    def test_round_trip_keys(self):
        for key in (_key(16, 1), _key(16, 2), _key(26, 3), _key(26, 4), SYNTHETIC_OWNER):
            data = cdkey.encode(cdkey.payload_for(key))
            self.assertEqual(len(data), 72)
            self.assertEqual(cdkey.decode(data), cdkey.payload_for(key))

    def test_ciphertext_differs_for_neighbouring_keys(self):
        a = cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC))
        other = ("X" if SYNTHETIC_CLASSIC[0] != "X" else "Y") + SYNTHETIC_CLASSIC[1:]
        b = cdkey.encode(cdkey.payload_for(other))
        self.assertNotEqual(a[:64], b[:64])

    def test_refuses_sizes_that_are_not_8_plus_64k(self):
        good = cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC))
        for n in (0, 1, 7, 8, 9, 63, 64, 65, 71, 73, 100, 128, 136):
            data = good[:min(n, 64)] + bytes(max(0, n - 64))
            with self.assertRaises(ValueError, msg=f"size {n}"):
                cdkey.decode(data)
        with self.assertRaises(ValueError):
            cdkey.decode(b"")

    def test_refuses_truncated_file(self):
        good = cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC))
        for cut in (1, 7, 8, 64):
            with self.assertRaises(ValueError):
                cdkey.decode(good[:-cut])

    def test_refuses_bad_checksum(self):
        good = bytearray(cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC)))
        good[-8] ^= 0x01
        with self.assertRaisesRegex(ValueError, "checksum"):
            cdkey.decode(bytes(good))

    def test_refuses_nonzero_trailer_byte_4(self):
        good = bytearray(cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC)))
        good[-4] = 1
        with self.assertRaisesRegex(ValueError, "byte 4"):
            cdkey.decode(bytes(good))

    def test_refuses_zero_payload_length(self):
        good = bytearray(cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC)))
        good[-3] = 0
        with self.assertRaisesRegex(ValueError, "length is zero"):
            cdkey.decode(bytes(good))

    def test_refuses_flipped_ciphertext_byte(self):
        good = bytearray(cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC)))
        good[0] ^= 0x80
        with self.assertRaises(ValueError):
            cdkey.decode(bytes(good))

    def test_string_rule_128_bytes(self):
        # the game accepts a string whose NUL lies within 128 bytes
        self.assertEqual(cdkey.decode(cdkey.encode(b"G" * 127 + b"\0")), b"G" * 127 + b"\0")
        with self.assertRaisesRegex(ValueError, "128"):
            cdkey.decode(cdkey.encode(b"G" * 128 + b"\0"))

    def test_empty_string_is_accepted_as_the_game_does(self):
        self.assertEqual(cdkey.decode(cdkey.encode(b"\0")), b"\0")

    def test_encode_needs_a_payload(self):
        for bad in (b"",):
            with self.assertRaises(ValueError):
                cdkey.encode(bad)


class KeyShapeTests(unittest.TestCase):
    def test_alphabet_16_and_26(self):
        self.assertEqual(len(cdkey.KEY_ALPHABET_16), 24)
        self.assertEqual(len(set(cdkey.KEY_ALPHABET_16)), 24)
        self.assertEqual(cdkey.KEY_ALPHABET_16, "246789BCDEFGHJKMNPRTVWXZ")
        self.assertEqual(cdkey.KEY_ALPHABET, cdkey.KEY_ALPHABET_16)
        self.assertNotIn("Y", cdkey.KEY_ALPHABET_16)
        self.assertEqual(len(cdkey.KEY_ALPHABET_26), 25)
        self.assertEqual(len(set(cdkey.KEY_ALPHABET_26)), 25)
        self.assertEqual(cdkey.KEY_ALPHABET_26, "246789BCDEFGHJKMNPRTVWXYZ")
        self.assertIn("Y", cdkey.KEY_ALPHABET_26)

    def test_normalise_key(self):
        k = cdkey.normalise_key("x822-94nk 8bcf\ng8fn", 16)
        self.assertEqual(k, SYNTHETIC_CLASSIC)
        self.assertEqual(cdkey.normalise_key(SYNTHETIC_CLASSIC, 16), SYNTHETIC_CLASSIC)
        self.assertEqual(cdkey.normalise_key(SYNTHETIC_CLASSIC, None, check_digit=True), SYNTHETIC_CLASSIC)
        # 26-char keys accept 'Y' and length=None
        y26 = "Y" + SYNTHETIC_EXPANSION[1:]
        self.assertEqual(cdkey.normalise_key("y" + SYNTHETIC_EXPANSION[1:], None, check_digit=True), y26)
        self.assertEqual(cdkey.normalise_key(y26, 26), y26)
        # 16-char key with invalid check digit is refused when check_digit=True
        bad_chk = ("2" if SYNTHETIC_CLASSIC[0] != "2" else "4") + SYNTHETIC_CLASSIC[1:]
        with self.assertRaisesRegex(cdkey.KeyShapeError, "check digit"):
            cdkey.normalise_key(bad_chk, None, check_digit=True)
        for bad, length in (("246789BCDEFGHJK", 16), ("246789BCDEFGHJKMM", 16),
                            ("Y46789BCDEFGHJKM", 16), ("146789BCDEFGHJKM", 16),
                            ("A46789BCDEFGHJKM", 16), ("7BKKT2EDCXG7W9WWR88W686RG", 26),
                            ("short", None), ("X" * 20, None)):
            with self.assertRaises(cdkey.KeyShapeError, msg=bad):
                cdkey.normalise_key(bad, length)

    def test_synthetic_classic_keys_pass_the_games_check(self):
        for seed in range(12):
            self.assertTrue(cdkey.classic_check_ok(_key(16, seed)), f"seed {seed}")

    def test_owner_name_rules(self):
        self.assertEqual(cdkey.normalise_owner("Jane Doe\n"), "Jane Doe")
        for bad in ("", "\n", "x" * 128, "tab\there", "caf\u00e9"):
            with self.assertRaises(cdkey.KeyShapeError, msg=repr(bad)):
                cdkey.normalise_owner(bad)


def _make_synthetic_game_dir(base: Path, *, symlink_archives: bool = False) -> tuple[Path, Path | None]:
    """Create a synthetic game folder with minimal v1 d2sfx.mpq and d2char.mpq.
    When symlink_archives=True, the pristine archives live in a separate
    read-only directory and the game folder holds symlinks to them."""
    game = base / "game"
    game.mkdir(parents=True, exist_ok=True)
    (game / "Game.exe").write_bytes(b"MZ placeholder, never executed")
    # 4 files + (listfile) = 5 entries -> build_mpq allocates 8 hash slots (3 free)
    sfx_bytes = mpq.build_mpq([
        ("data\\global\\sfx\\click.wav", b"RIFF-sfx-placeholder"),
        ("data\\global\\sfx\\pad1.wav", b"RIFF-sfx-pad1"),
        ("data\\global\\sfx\\pad2.wav", b"RIFF-sfx-pad2"),
        ("data\\global\\sfx\\pad3.wav", b"RIFF-sfx-pad3"),
    ], version=1, header_at=0)
    char_bytes = mpq.build_mpq([
        ("data\\global\\chars\\am\\am.cof", b"COF-char-placeholder"),
        ("data\\global\\chars\\am\\pad1.cof", b"COF-char-pad1"),
        ("data\\global\\chars\\am\\pad2.cof", b"COF-char-pad2"),
        ("data\\global\\chars\\am\\pad3.cof", b"COF-char-pad3"),
    ], version=1, header_at=0)
    if symlink_archives:
        pristine = base / "pristine"
        pristine.mkdir(parents=True, exist_ok=True)
        sfx_src = pristine / "d2sfx.mpq"
        char_src = pristine / "d2char.mpq"
        sfx_src.write_bytes(sfx_bytes)
        char_src.write_bytes(char_bytes)
        os.chmod(sfx_src, 0o444)
        os.chmod(char_src, 0o444)
        os.symlink(sfx_src, game / "d2sfx.mpq")
        os.symlink(char_src, game / "d2char.mpq")
        return game, pristine
    (game / "d2sfx.mpq").write_bytes(sfx_bytes)
    (game / "d2char.mpq").write_bytes(char_bytes)
    return game, None


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


class InstallerTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="d2r-cdkey-test-")
        self.base = Path(self._tmp.name)

    def tearDown(self):
        # Ensure read-only pristine files can be cleaned up
        pristine = self.base / "pristine"
        if pristine.is_dir():
            for f in pristine.iterdir():
                os.chmod(f, 0o644)
        self._tmp.cleanup()

    def test_retail_archive_install_replaces_symlinks_and_uninstall_restores_sha256(self):
        game, pristine = _make_synthetic_game_dir(self.base, symlink_archives=True)
        sfx_pristine = pristine / "d2sfx.mpq"
        char_pristine = pristine / "d2char.mpq"
        sfx_orig_sha = _sha256(sfx_pristine)
        char_orig_sha = _sha256(char_pristine)

        receipt = cdkey.install(str(game), SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER)
        self.assertIsNotNone(receipt)

        # Symlinks were replaced by real files; pristine targets untouched!
        self.assertFalse((game / "d2sfx.mpq").is_symlink())
        self.assertFalse((game / "d2char.mpq").is_symlink())
        self.assertEqual(_sha256(sfx_pristine), sfx_orig_sha)
        self.assertEqual(_sha256(char_pristine), char_orig_sha)

        # Receipt exists beside archives and contains NO key material.
        rec_file = Path(cdkey.receipt_path(str(game)))
        self.assertTrue(rec_file.is_file())
        rec_text = rec_file.read_text()
        for secret in (SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER):
            self.assertNotIn(secret, rec_text)
        rec_json = json.loads(rec_text)
        self.assertEqual(rec_json["archives"]["d2sfx.mpq"]["original"]["sha256"], sfx_orig_sha)
        self.assertEqual(rec_json["archives"]["d2char.mpq"]["original"]["sha256"], char_orig_sha)

        # No loose key files and no D2.ini were written.
        self.assertFalse((game / "font").exists())
        self.assertFalse((game / "data").exists())
        self.assertFalse((game / "D2.ini").exists())

        # read_installed decodes all three from the archives.
        found = cdkey.read_installed(str(game))
        self.assertEqual(found["classic"], cdkey.payload_for(SYNTHETIC_CLASSIC))
        self.assertEqual(found["expansion"], cdkey.payload_for(SYNTHETIC_EXPANSION))
        self.assertEqual(found["owner"], cdkey.payload_for(SYNTHETIC_OWNER))
        self.assertEqual(found["errors"], [])
        self.assertTrue(found["sources"]["classic"].startswith("d2sfx.mpq:"))
        self.assertTrue(found["sources"]["expansion"].startswith("d2char.mpq:"))
        self.assertTrue(found["sources"]["owner"].startswith("d2sfx.mpq:"))

        # Double-install is refused without uninstall.
        with self.assertRaisesRegex(cdkey.InstallError, "already installed"):
            cdkey.install(str(game), SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION)

        # Uninstall strips and restores exact original SHA-256.
        cdkey.uninstall_archives(str(game))
        self.assertFalse(rec_file.exists())
        self.assertEqual(_sha256(game / "d2sfx.mpq"), sfx_orig_sha)
        self.assertEqual(_sha256(game / "d2char.mpq"), char_orig_sha)
        found_after = cdkey.read_installed(str(game))
        self.assertIsNone(found_after["classic"])
        self.assertIsNone(found_after["expansion"])
        self.assertIsNone(found_after["owner"])

    def test_uninstall_refuses_tampered_archive(self):
        game, _ = _make_synthetic_game_dir(self.base, symlink_archives=False)
        cdkey.install(str(game), SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION)
        sfx = game / "d2sfx.mpq"
        data = bytearray(sfx.read_bytes())
        data[0x22] ^= 0xFF
        sfx.write_bytes(bytes(data))
        tampered = sfx.read_bytes()
        with self.assertRaisesRegex(cdkey.InstallError, "SHA-256"):
            cdkey.uninstall_archives(str(game))
        self.assertEqual(sfx.read_bytes(), tampered)
        self.assertTrue(Path(cdkey.receipt_path(str(game))).is_file())

    def test_loose_install_writes_files_with_mode_0600(self):
        game = self.base / "loose"
        (game / "font").mkdir(parents=True)
        (game / "patch_d2.mpq").write_bytes(b"")
        (game / "font" / "font.gid").write_bytes(b"stale")
        os.chmod(game / "font" / "font.gid", 0o644)

        cdkey.install(str(game), SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, loose_direct=True)
        p = {name: game.joinpath(*parts) for name, parts in cdkey.SLOT_FILES}
        want = {p["classic"], p["expansion"]}
        got = {f for f in game.rglob("*") if f.is_file()} - {game / "patch_d2.mpq"}
        self.assertEqual(got, want)
        for f in want:
            self.assertEqual(stat.S_IMODE(f.stat().st_mode), 0o600, f)
        self.assertEqual(p["classic"].read_bytes(), cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC)))
        self.assertEqual(p["expansion"].read_bytes(),
                         cdkey.encode(cdkey.payload_for(SYNTHETIC_EXPANSION)))
        self.assertNotIn(SYNTHETIC_CLASSIC.encode(), p["classic"].read_bytes())
        found = cdkey.read_installed(str(game))
        self.assertEqual(found["classic"], cdkey.payload_for(SYNTHETIC_CLASSIC))
        self.assertEqual(found["expansion"], cdkey.payload_for(SYNTHETIC_EXPANSION))
        self.assertIsNone(found["owner"])
        self.assertEqual(found["errors"], [])


class CommandLineTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="d2r-cdkey-test-")
        self.base = Path(self._tmp.name)
        self.game, _ = _make_synthetic_game_dir(self.base, symlink_archives=False)
        self.keys = f"{SYNTHETIC_CLASSIC}\n{SYNTHETIC_EXPANSION}\n{SYNTHETIC_OWNER}\n"
        self.keys_no_owner = f"{SYNTHETIC_CLASSIC}\n{SYNTHETIC_EXPANSION}\n"

    def tearDown(self):
        self._tmp.cleanup()

    def run_cli(self, args, stdin=""):
        out, err = io.StringIO(), io.StringIO()
        with mock.patch("sys.stdin", io.StringIO(stdin)), \
                redirect_stdout(out), redirect_stderr(err):
            rc = cdkey.main([*args, "--game-dir", str(self.game)])
        return rc, out.getvalue(), err.getvalue()

    def test_retail_install_show_verify_uninstall(self):
        sfx_orig = _sha256(self.game / "d2sfx.mpq")
        char_orig = _sha256(self.game / "d2char.mpq")

        # Optional 3rd line (owner) works even without --owner
        rc, out, err = self.run_cli(["install"], self.keys)
        self.assertEqual(rc, 0, err)
        for secret in (SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER):
            self.assertNotIn(secret, out + err)
        self.assertIn("d2sfx.mpq:", out)
        self.assertIn("d2char.mpq:", out)
        self.assertNotIn("D2.ini", out + err)

        # Double-install refused
        rc, out, err = self.run_cli(["install"], self.keys)
        self.assertEqual(rc, 2)
        self.assertIn("already installed", err)

        # show reads from archives without D2.ini warning
        rc, out, _ = self.run_cli(["show"])
        self.assertEqual(rc, 0)
        self.assertIn("classic: ************G8FN", out)
        self.assertIn("expansion: **********************6RG7", out)
        self.assertIn("owner: ***********wner", out)
        self.assertNotIn("D2.ini", out)
        for secret in (SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER):
            self.assertNotIn(secret, out)

        # verify reads from archives
        rc, out, _ = self.run_cli(["verify"], self.keys_no_owner)
        self.assertEqual(rc, 0)
        self.assertIn("classic: OK", out)
        self.assertIn("expansion: OK", out)
        rc, out, _ = self.run_cli(["verify"], f"{SYNTHETIC_CLASSIC}\n{_key(26, 99)}\n")
        self.assertEqual(rc, 1)
        self.assertIn("expansion: MISMATCH", out)
        self.assertNotIn(_key(26, 99), out)

        # uninstall restores original archives
        rc, out, err = self.run_cli(["uninstall"])
        self.assertEqual(rc, 0, err)
        self.assertIn("restored: d2sfx.mpq", out)
        self.assertIn("restored: d2char.mpq", out)
        self.assertEqual(_sha256(self.game / "d2sfx.mpq"), sfx_orig)
        self.assertEqual(_sha256(self.game / "d2char.mpq"), char_orig)

        # Second uninstall refused
        rc, _, err = self.run_cli(["uninstall"])
        self.assertEqual(rc, 2)
        self.assertIn("no receipt", err)

    def test_classic_only_archive_install(self):
        # classic_only archive install
        char_orig = _sha256(self.game / "d2char.mpq")
        rc, out, err = self.run_cli(["install", "--classic-only"], SYNTHETIC_CLASSIC + "\n")
        self.assertEqual(rc, 0, err)
        self.assertIn("d2sfx.mpq:", out)
        self.assertNotIn("d2char.mpq", out)
        self.assertEqual(_sha256(self.game / "d2char.mpq"), char_orig)
        rc, out, _ = self.run_cli(["verify", "--classic-only"], SYNTHETIC_CLASSIC + "\n")
        self.assertEqual(rc, 0)
        self.assertIn("classic: OK", out)

    def test_digital_26_and_retail_16_pairs_and_replace(self):
        sfx_orig = _sha256(self.game / "d2sfx.mpq")
        char_orig = _sha256(self.game / "d2char.mpq")

        # 26-char Classic (with 'Y') + 26-char Expansion (with 'Y')
        c26 = "Y" + _key(26, 10)[1:]
        e26 = "Y" + _key(26, 20)[1:]
        rc, out, err = self.run_cli(["install"], f"{c26}\n{e26}\n")
        self.assertEqual(rc, 0, err)
        rc, out, _ = self.run_cli(["verify"], f"{c26}\n{e26}\n")
        self.assertEqual(rc, 0, out)
        self.assertIn(f"classic: OK {cdkey.mask(c26)}", out)
        self.assertIn(f"expansion: OK {cdkey.mask(e26)}", out)

        # --replace installs a 16+16 retail pair cleanly
        c16 = _key(16, 30)
        e16 = _key(16, 40)
        rc, out, err = self.run_cli(["install", "--replace"], f"{c16}\n{e16}\n")
        self.assertEqual(rc, 0, err)
        rc, out, _ = self.run_cli(["verify"], f"{c16}\n{e16}\n")
        self.assertEqual(rc, 0, out)
        self.assertIn(f"classic: OK {cdkey.mask(c16)}", out)
        self.assertIn(f"expansion: OK {cdkey.mask(e16)}", out)

        # uninstall still restores exact original pristine SHA-256
        rc, out, err = self.run_cli(["uninstall"])
        self.assertEqual(rc, 0, err)
        self.assertEqual(_sha256(self.game / "d2sfx.mpq"), sfx_orig)
        self.assertEqual(_sha256(self.game / "d2char.mpq"), char_orig)

    def test_loose_direct_fallback(self):
        rc, out, err = self.run_cli(["install", "--loose-direct", "--owner"], self.keys)
        self.assertEqual(rc, 0, err)
        for secret in (SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER):
            self.assertNotIn(secret, out + err)
        self.assertIn("font/font.gid", out)
        self.assertIn("data/global/chars/am/cof/amblxbow.cof", out)
        self.assertIn("font/font.clh", out)
        self.assertEqual((self.game / "D2.ini").read_text(), "[FILEIO]\nDIRECT=1\n")
        for _name, parts in cdkey.SLOT_FILES:
            self.assertEqual(stat.S_IMODE(self.game.joinpath(*parts).stat().st_mode), 0o600)

        rc, out, _ = self.run_cli(["show"])
        self.assertEqual(rc, 0)
        self.assertIn("classic: ************G8FN", out)
        self.assertNotIn("D2.ini", out)

    def test_bad_input_writes_nothing(self):
        sfx_orig = _sha256(self.game / "d2sfx.mpq")
        char_orig = _sha256(self.game / "d2char.mpq")
        before = sorted(str(p) for p in self.game.rglob("*"))
        for stdin in ("", "SHORT\nx\n", f"{SYNTHETIC_CLASSIC}\n", "Y82294NK8BCFG8FN\nx\n",
                      f"{SYNTHETIC_CLASSIC}\n{SYNTHETIC_EXPANSION}\n\n"):
            args = ["install"] + (["--owner"] if stdin.endswith("\n\n") else [])
            rc, out, err = self.run_cli(args, stdin)
            self.assertEqual(rc, 2, (stdin, err))
        self.assertEqual(sorted(str(p) for p in self.game.rglob("*")), before)
        self.assertEqual(_sha256(self.game / "d2sfx.mpq"), sfx_orig)
        self.assertEqual(_sha256(self.game / "d2char.mpq"), char_orig)

    def test_verify_without_files(self):
        rc, out, _ = self.run_cli(["verify"], self.keys_no_owner)
        self.assertEqual(rc, 1)
        self.assertIn("classic: NOT INSTALLED", out)
        self.assertIn("expansion: NOT INSTALLED", out)
        rc, out, _ = self.run_cli(["verify"], "nonsense\n")
        self.assertEqual(rc, 2)

    def test_refuses_a_folder_that_is_not_a_game_folder(self):
        empty = self.base / "empty"
        empty.mkdir()
        out, err = io.StringIO(), io.StringIO()
        with mock.patch("sys.stdin", io.StringIO(self.keys)), \
                redirect_stdout(out), redirect_stderr(err):
            rc = cdkey.main(["install", "--game-dir", str(empty)])
        self.assertEqual(rc, 2)
        self.assertIn("not a game folder", err.getvalue())
        self.assertEqual(list(empty.iterdir()), [])
        with mock.patch("sys.stdin", io.StringIO(self.keys)), \
                redirect_stdout(out), redirect_stderr(err):
            rc = cdkey.main(["install", "--game-dir", str(empty), "--loose-direct", "--force"])
        self.assertEqual(rc, 0, err.getvalue())
        self.assertTrue((empty / "font" / "font.gid").is_file())

    def test_enable_direct(self):
        rc, out, _ = self.run_cli(["enable-direct"])
        self.assertEqual(rc, 0)
        self.assertEqual((self.game / "D2.ini").read_text(), "[FILEIO]\nDIRECT=1\n")
        rc, out, _ = self.run_cli(["enable-direct"])
        self.assertEqual(rc, 0)
        self.assertIn("already", out)
        (self.game / "D2.ini").write_text("[VIDEO]\nWINDOW=1\n")
        before = (self.game / "D2.ini").read_text()
        rc, _, err = self.run_cli(["enable-direct"])
        self.assertEqual(rc, 2)
        self.assertIn("by hand", err)
        self.assertEqual((self.game / "D2.ini").read_text(), before)


class AgainstTheGameTests(unittest.TestCase):
    """The retail x86 decoder and encoder, run under Unicorn from the
    player's own Game.exe, beside this module."""

    def test_x86_oracle(self):
        venv = os.environ.get("D2R_CDKEY_VENV", "")
        if not GAME_114D.is_file():
            self.skipTest("priv/game/1.14d/Game.exe is not on this tree")
        if not venv or not os.path.isfile(venv):
            self.skipTest("set D2R_CDKEY_VENV to a Python with Unicorn "
                          "(build/<round>/venv/bin/python)")
        p = subprocess.run([venv, str(X86_VERIFY), "--count", "4"],
                           capture_output=True, text=True, cwd=str(REPO_ROOT))
        if p.returncode != 0:
            sys.stderr.write(p.stdout[-3000:] + p.stderr[-2000:])
        self.assertEqual(p.returncode, 0, "verify_cdkey_x86.py reported a failed check")
        self.assertIn(" 0 failed", p.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
