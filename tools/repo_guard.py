#!/usr/bin/env python3
"""repo_guard.py — keep Blizzard binaries/assets out of the git tree.

Repo policy (docs/LEGAL.md): NO Blizzard binaries or assets may ever be
committed; user-supplied game files live in gitignored priv/ and reference/.

Fails with exit code 2 if any git-tracked file:
  * starts with the PE header magic b"MZ",
  * contains the MPQ archive signature b"MPQ\\x1a" within its first 1 MiB,
  * has a blocked extension (.mpq/.exe/.dll/.d2s), or
  * lives under a blocked path (priv/, reference/, build/) or matches *.gpr.

Modes:
  staged   files in the index that differ from HEAD (pre-commit use)
  tree     every file git tracks (git ls-files)
With no arguments, both modes are checked.

Stdlib only; exit codes: 0 clean, 1 operational error, 2 violations found.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path, PurePosixPath

MZ_MAGIC = b"MZ"
MPQ_MAGIC = b"MPQ\x1a"  # standard MPQ archive signature
SCAN_LIMIT = 1 << 20  # inspect the first 1 MiB of each file

BLOCKED_EXTENSIONS = {".mpq", ".exe", ".dll", ".d2s", ".ppm"}
BLOCKED_DIRS = {"priv", "reference", "build"}
BLOCKED_SUFFIX = ".gpr"

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_VIOLATIONS = 2


def _run_git(args: list[str], cwd: Path, *, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *args], cwd=cwd, capture_output=True, check=check)


def git_repo_root() -> Path:
    proc = _run_git(["rev-parse", "--show-toplevel"], Path.cwd(), check=False)
    if proc.returncode != 0:
        sys.stderr.write("repo_guard: error: not inside a git repository\n")
        raise SystemExit(EXIT_ERROR)
    return Path(proc.stdout.decode("utf-8", "surrogateescape").strip())


def _listed_paths(proc: subprocess.CompletedProcess) -> list[str]:
    """Decode NUL-separated git output into root-relative path strings."""
    if proc.returncode != 0:
        detail = proc.stderr.decode("utf-8", "replace").strip()
        sys.stderr.write(f"repo_guard: git failed: {detail}\n")
        raise SystemExit(EXIT_ERROR)
    return [p for p in proc.stdout.decode("utf-8", "surrogateescape").split("\0") if p]


def list_files(root: Path, mode: str) -> list[str]:
    if mode == "staged":
        return _listed_paths(_run_git(["diff", "--cached", "--name-only", "-z"], root, check=False))
    return _listed_paths(_run_git(["ls-files", "-z"], root, check=False))


def read_blob(root: Path, relpath: str, from_index: bool) -> bytes | None:
    """Return file head bytes; index mode reads the staged blob, tree mode the
    worktree copy. None means unreadable (e.g. staged deletion) — name checks
    still apply."""
    if from_index:
        proc = _run_git(["show", f":{relpath}"], root, check=False)
        return proc.stdout[:SCAN_LIMIT] if proc.returncode == 0 else None
    full = os.path.join(os.fsencode(root), os.fsencode(relpath))
    try:
        with open(full, "rb") as fh:
            return fh.read(SCAN_LIMIT)
    except OSError:
        return None


def path_violations(relpath: str) -> list[str]:
    reasons = []
    p = PurePosixPath(relpath)
    ext = p.suffix.lower()
    if ext in BLOCKED_EXTENSIONS:
        reasons.append(f"blocked extension '{ext}'")
    if ext == BLOCKED_SUFFIX:
        reasons.append("blocked Ghidra project file ('*.gpr')")
    blocked_dirs = sorted(set(p.parts[:-1]) & BLOCKED_DIRS)
    if blocked_dirs:
        reasons.append("blocked path under " + " ".join(f"'{d}/'" for d in blocked_dirs))
    return reasons


def content_violations(blob: bytes) -> list[str]:
    reasons = []
    if blob.startswith(MZ_MAGIC):
        reasons.append("PE/MZ header (Windows executable)")
    if MPQ_MAGIC in blob[:SCAN_LIMIT]:
        reasons.append("MPQ archive signature")
    # Netpbm family (PPM/PGM/PBM): rendered-frame evidence belongs in
    # gitignored build/, never in git — catches renamed copies too.
    if len(blob) >= 3 and blob[:1] == b"P" and blob[1:2] in b"123456" and blob[2:3] in b" \t\r\n":
        reasons.append("netpbm image (PPM/PGM/PBM) — rendered evidence is build/ only")
    return reasons


def collect(root: Path, mode: str) -> list[tuple[str, str, str]]:
    from_index = mode == "staged"
    violations = []
    for relpath in list_files(root, mode):
        reasons = path_violations(relpath)
        blob = read_blob(root, relpath, from_index)
        if blob is not None:
            reasons += content_violations(blob)
        violations.extend((mode, relpath, reason) for reason in reasons)
    return violations


def print_report(violations: list[tuple[str, str, str]]) -> None:
    if not violations:
        print("repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)")
        return
    rows = sorted(set(violations))
    headers = ("MODE", "PATH", "REASON")
    widths = [max(len(h), max(len(row[i]) for row in rows)) for i, h in enumerate(headers)]
    print("  ".join(h.ljust(w) for h, w in zip(headers, widths)))
    print("  ".join("-" * w for w in widths))
    for mode, path, reason in rows:
        print("  ".join([mode.ljust(widths[0]), path.ljust(widths[1]), reason]))
    print(f"\nrepo_guard: {len(rows)} violation(s) — refusing (see docs/LEGAL.md)")
    print("Remove tracked copies with: git rm --cached <path>")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Fail if git tracks Blizzard binaries/assets (docs/LEGAL.md policy).",
        epilog="modes: staged (index vs HEAD), tree (all tracked files); default: both",
    )
    parser.add_argument(
        "modes",
        nargs="*",
        choices=("staged", "tree"),
        metavar="MODE",
        help="which file set to check (default: staged + tree)",
    )
    args = parser.parse_args(argv)
    root = git_repo_root()

    violations: list[tuple[str, str, str]] = []
    for mode in args.modes or ("staged", "tree"):
        violations += collect(root, mode)

    print_report(violations)
    return EXIT_VIOLATIONS if violations else EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
