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

import io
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
sys.path.insert(0, str(REPO_ROOT / "tools" / "bnet"))

import cdkey  # noqa: E402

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
    def test_alphabet_is_24_characters_without_y(self):
        self.assertEqual(len(cdkey.KEY_ALPHABET), 24)
        self.assertEqual(len(set(cdkey.KEY_ALPHABET)), 24)
        self.assertEqual(cdkey.KEY_ALPHABET, "246789BCDEFGHJKMNPRTVWXZ")
        self.assertNotIn("Y", cdkey.KEY_ALPHABET)

    def test_normalise_key(self):
        k = cdkey.normalise_key("x822-94nk 8bcf\ng8fn", 16)
        self.assertEqual(k, SYNTHETIC_CLASSIC)
        self.assertEqual(cdkey.normalise_key(SYNTHETIC_CLASSIC, 16), SYNTHETIC_CLASSIC)
        for bad, length in (("246789BCDEFGHJK", 16), ("246789BCDEFGHJKMM", 16),
                            ("Y46789BCDEFGHJKM", 16), ("146789BCDEFGHJKM", 16),
                            ("A46789BCDEFGHJKM", 16), ("7BKKT2EDCXG7W9WWR88W686RG", 26)):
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


class InstallerTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="d2r-cdkey-test-")
        self.base = Path(self._tmp.name)
        self.game = self.base / "game"
        (self.game / "font").mkdir(parents=True)          # a stale, world-readable file
        (self.game / "patch_d2.mpq").write_bytes(b"")
        (self.game / "font" / "font.gid").write_bytes(b"stale")
        os.chmod(self.game / "font" / "font.gid", 0o644)

    def tearDown(self):
        self._tmp.cleanup()

    def paths(self):
        return {name: self.game.joinpath(*parts) for name, parts in cdkey.SLOT_FILES}

    def test_install_writes_the_two_files_with_mode_0600(self):
        cdkey.install(str(self.game), SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION)
        p = self.paths()
        want = {p["classic"], p["expansion"]}
        got = {f for f in self.game.rglob("*") if f.is_file()} - {self.game / "patch_d2.mpq"}
        self.assertEqual(got, want)
        for f in want:
            self.assertEqual(stat.S_IMODE(f.stat().st_mode), 0o600, f)
        self.assertEqual(p["classic"].read_bytes(), cdkey.encode(cdkey.payload_for(SYNTHETIC_CLASSIC)))
        self.assertEqual(p["expansion"].read_bytes(),
                         cdkey.encode(cdkey.payload_for(SYNTHETIC_EXPANSION)))
        self.assertNotIn(SYNTHETIC_CLASSIC.encode(), p["classic"].read_bytes())   # never plain
        found = cdkey.read_installed(str(self.game))
        self.assertEqual(found["classic"], cdkey.payload_for(SYNTHETIC_CLASSIC))
        self.assertEqual(found["expansion"], cdkey.payload_for(SYNTHETIC_EXPANSION))
        self.assertIsNone(found["owner"])
        self.assertEqual(found["errors"], [])

    def test_install_owner_and_classic_only(self):
        cdkey.install(str(self.game), SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER)
        owner = cdkey.read_installed(str(self.game))["owner"]
        self.assertEqual(owner.split(b"\0", 1)[0].decode("ascii"), SYNTHETIC_OWNER)
        other = self.base / "classic-only"
        cdkey.install(str(other), SYNTHETIC_CLASSIC, None)
        self.assertTrue((other / "font" / "font.gid").is_file())
        self.assertFalse((other / "data").exists())


class CommandLineTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="d2r-cdkey-test-")
        self.base = Path(self._tmp.name)
        self.game = self.base / "game"
        self.game.mkdir()
        (self.game / "Game.exe").write_bytes(b"MZ placeholder, never executed")
        self.keys = f"{SYNTHETIC_CLASSIC}\n{SYNTHETIC_EXPANSION}\n{SYNTHETIC_OWNER}\n"

    def tearDown(self):
        self._tmp.cleanup()

    def run_cli(self, args, stdin=""):
        out, err = io.StringIO(), io.StringIO()
        with mock.patch("sys.stdin", io.StringIO(stdin)), \
                redirect_stdout(out), redirect_stderr(err):
            rc = cdkey.main([*args, "--game-dir", str(self.game)])
        return rc, out.getvalue(), err.getvalue()

    def test_install_show_verify(self):
        self.assertFalse(self.game.joinpath("font").exists())
        rc, out, err = self.run_cli(["install", "--owner"], self.keys)
        self.assertEqual(rc, 0, err)
        for secret in (SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER):
            self.assertNotIn(secret, out + err)
        self.assertIn("font/font.gid", out)
        self.assertIn("data/global/chars/am/cof/amblxbow.cof", out)
        self.assertIn("font/font.clh", out)
        self.assertIn("D2.ini is absent", err)          # the visibility warning
        for name, parts in cdkey.SLOT_FILES:
            self.assertEqual(stat.S_IMODE(self.game.joinpath(*parts).stat().st_mode), 0o600)

        rc, out, _ = self.run_cli(["show"])
        self.assertEqual(rc, 0)
        self.assertIn("classic: ************G8FN", out)
        self.assertIn("expansion: **********************6RG7", out)
        self.assertIn("owner: ***********wner", out)
        for secret in (SYNTHETIC_CLASSIC, SYNTHETIC_EXPANSION, SYNTHETIC_OWNER):
            self.assertNotIn(secret, out)

        rc, out, _ = self.run_cli(["verify"], self.keys)
        self.assertEqual(rc, 0)
        self.assertIn("classic: OK", out)
        self.assertIn("expansion: OK", out)
        rc, out, _ = self.run_cli(["verify"], f"{SYNTHETIC_CLASSIC}\n{_key(26, 99)}\n")
        self.assertEqual(rc, 1)
        self.assertIn("expansion: MISMATCH", out)
        self.assertNotIn(_key(26, 99), out)

    def test_classic_only_writes_one_file(self):
        rc, out, err = self.run_cli(["install", "--classic-only"], SYNTHETIC_CLASSIC + "\n")
        self.assertEqual(rc, 0, err)
        self.assertTrue((self.game / "font" / "font.gid").is_file())
        self.assertFalse((self.game / "data").exists())
        self.assertFalse((self.game / "font" / "font.clh").exists())

    def test_bad_input_writes_nothing(self):
        before = sorted(str(p) for p in self.game.rglob("*"))
        for stdin in ("", "SHORT\nx\n", f"{SYNTHETIC_CLASSIC}\n", "Y82294NK8BCFG8FN\nx\n",
                      f"{SYNTHETIC_CLASSIC}\n{SYNTHETIC_EXPANSION}\n\n"):
            args = ["install"] + (["--owner"] if stdin.endswith("\n\n") else [])
            rc, out, err = self.run_cli(args, stdin)
            self.assertEqual(rc, 2, (stdin, err))
        self.assertEqual(sorted(str(p) for p in self.game.rglob("*")), before)

    def test_verify_without_files(self):
        rc, out, _ = self.run_cli(["verify"], self.keys)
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
            rc = cdkey.main(["install", "--game-dir", str(empty), "--force"])
        self.assertEqual(rc, 0, err.getvalue())         # explicit --force writes
        self.assertTrue((empty / "font" / "font.gid").is_file())

    def test_enable_direct(self):
        rc, out, _ = self.run_cli(["enable-direct"])
        self.assertEqual(rc, 0)
        self.assertEqual((self.game / "D2.ini").read_text(), "[FILEIO]\nDIRECT=1\n")
        rc, out, _ = self.run_cli(["enable-direct"])
        self.assertEqual(rc, 0)
        self.assertIn("already", out)
        rc, out, _ = self.run_cli(["show"])
        self.assertNotIn("D2.ini", out)                # no warning once it is on
        (self.game / "D2.ini").write_text("[VIDEO]\nWINDOW=1\n")
        before = (self.game / "D2.ini").read_text()
        rc, _, err = self.run_cli(["enable-direct"])
        self.assertEqual(rc, 2)
        self.assertIn("by hand", err)
        self.assertEqual((self.game / "D2.ini").read_text(), before)   # never rewritten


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
