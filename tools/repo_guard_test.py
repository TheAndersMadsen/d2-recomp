#!/usr/bin/env python3
"""Self-test for repo_guard.py.

Builds throwaway git repos in a tmpdir (git CLI + stdlib only) and checks that
the guard flags committed Blizzard binaries/assets while staying quiet on
clean, gitignored, and untracked content.

Run: python3 tools/repo_guard_test.py
"""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
GUARD = HERE / "repo_guard.py"

MZ_BLOB = b"MZ" + b"\x90\x00" * 16
MPQ_SIG = b"MPQ\x1a"


def git(repo: Path, *args: str) -> str:
    proc = subprocess.run(["git", *args], cwd=repo, capture_output=True, text=True)
    if proc.returncode != 0:
        raise AssertionError(f"git {args} failed: {proc.stderr.strip()}")
    return proc.stdout


def write(repo: Path, relpath: str, data: bytes) -> Path:
    path = repo / relpath
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return path


def commit_all(repo: Path, message: str = "init", force: bool = False) -> None:
    git(repo, "add", *(("-f",) if force else ()), "-A")
    git(repo, "-c", "commit.gpgsign=false", "commit", "-qm", message)


class RepoGuardTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory(prefix="repo_guard_test_")
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name) / "repo"
        self.repo.mkdir()
        git(self.repo, "init", "-q")
        git(self.repo, "config", "user.email", "guard@test")
        git(self.repo, "config", "user.name", "guard")
        git(self.repo, "config", "commit.gpgsign", "false")

    # -- helpers ---------------------------------------------------------

    def run_guard(self, repo: Path | None = None, *modes: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, str(GUARD), *modes],
            cwd=repo or self.repo,
            capture_output=True,
            text=True,
        )

    def assert_clean(self, repo: Path | None = None, *modes: str) -> subprocess.CompletedProcess:
        proc = self.run_guard(repo, *modes)
        self.assertEqual(
            proc.returncode, 0, f"expected clean, got {proc.returncode}:\n{proc.stdout}{proc.stderr}"
        )
        self.assertIn("clean", proc.stdout)
        return proc

    def assert_flagged(self, needle: str, repo: Path | None = None, *modes: str) -> subprocess.CompletedProcess:
        proc = self.run_guard(repo, *modes)
        self.assertEqual(
            proc.returncode, 2, f"expected exit 2, got {proc.returncode}:\n{proc.stdout}{proc.stderr}"
        )
        self.assertIn(needle, proc.stdout)
        return proc

    # -- tests -----------------------------------------------------------

    def test_clean_repo_passes(self) -> None:
        write(self.repo, "README.md", b"# clean\n")
        commit_all(self.repo)
        self.assert_clean()  # no modes → default staged + tree

    def test_committed_mz_file_flagged(self) -> None:
        # .bin extension: proves the content check works independently of name checks
        write(self.repo, "data/payload.bin", MZ_BLOB)
        commit_all(self.repo)
        proc = self.assert_flagged("data/payload.bin")
        self.assertIn("PE/MZ", proc.stdout)
        self.assertIn("PATH", proc.stdout)

    def test_mpq_signature_in_text_file_flagged(self) -> None:
        blob = b"notes about the archive format, magic: " + MPQ_SIG + b" follows\n"
        write(self.repo, "docs/notes.txt", blob)
        commit_all(self.repo)
        proc = self.assert_flagged("docs/notes.txt")
        self.assertIn("MPQ archive signature", proc.stdout)

    def test_ppm_extension_flagged(self) -> None:
        # rendered-frame evidence (Blizzard-derived) must stay in build/
        write(self.repo, "authored_out/frame.ppm", b"P6\n2 2\n255\n" + b"\x00" * 12)
        commit_all(self.repo)
        proc = self.assert_flagged("authored_out/frame.ppm")
        self.assertIn("blocked extension '.ppm'", proc.stdout)

    def test_netpbm_content_in_renamed_file_flagged(self) -> None:
        # renamed copy: content check catches the netpbm header regardless of name
        write(self.repo, "data/snapshot.dat", b"P6\n16 16\n255\n" + b"\x01" * 16)
        commit_all(self.repo)
        proc = self.assert_flagged("data/snapshot.dat")
        self.assertIn("netpbm image", proc.stdout)

    def test_mpq_signature_beyond_1mib_ignored(self) -> None:
        blob = b"A" * ((1 << 20) + 16) + MPQ_SIG  # magic sits past the 1 MiB scan window
        write(self.repo, "big.bin", blob)
        commit_all(self.repo)
        self.assert_clean()

    def test_blocked_extensions_flagged(self) -> None:
        for name in ("game.mpq", "tool.exe", "lib.dll", "hero.d2s", "GAME.MPQ"):
            write(self.repo, name, b"not really a binary\n")
        commit_all(self.repo, force=True)
        for name in ("game.mpq", "tool.exe", "lib.dll", "hero.d2s", "GAME.MPQ"):
            self.assert_flagged(name)

    def test_blocked_paths_flagged(self) -> None:
        write(self.repo, "priv/data.txt", b"user supplied\n")
        write(self.repo, "reference/clone.c", b"study only\n")
        write(self.repo, "build/out.o", b"\x00\x01\x02\n")
        write(self.repo, "ghidra-proj/proj.gpr", b"scratch\n")
        commit_all(self.repo, force=True)
        proc = self.run_guard(None, "tree")
        self.assertEqual(proc.returncode, 2, proc.stdout)
        for needle in ("priv/data.txt", "reference/clone.c", "build/out.o", "proj.gpr"):
            self.assertIn(needle, proc.stdout)

    def test_gitignored_untracked_binary_is_clean(self) -> None:
        write(self.repo, ".gitignore", b"priv/\n*.mpq\n")
        write(self.repo, "README.md", b"# clean\n")
        commit_all(self.repo)
        write(self.repo, "priv/game.mpq", MPQ_SIG + b"\x00" * 8)  # untracked, ignored
        write(self.repo, "patch.mpq", MPQ_SIG + b"\x00" * 8)  # untracked, ignored
        self.assert_clean()

    def test_staged_mode_tracks_index_not_head(self) -> None:
        write(self.repo, "README.md", b"# clean\n")
        commit_all(self.repo)
        write(self.repo, "bad.exe", MZ_BLOB)
        # Not staged yet: 'staged' passes even though the worktree copy exists.
        self.assert_clean(None, "staged")
        git(self.repo, "add", "-f", "bad.exe")
        self.assert_flagged("bad.exe", None, "staged")
        commit_all(self.repo, message="oops", force=True)
        # Committed: 'staged' (index vs HEAD) is quiet again, 'tree' still flags.
        self.assert_clean(None, "staged")
        self.assert_flagged("bad.exe", None, "tree")

    def test_staged_mode_on_unborn_head(self) -> None:
        write(self.repo, "README.md", b"x\n")
        write(self.repo, "bad.mpq", b"\x00" * 16)
        git(self.repo, "add", "-f", "bad.mpq")
        # First commit not made yet; guard must still handle the index.
        self.assert_flagged("bad.mpq", None, "staged")


if __name__ == "__main__":
    unittest.main(verbosity=2)
