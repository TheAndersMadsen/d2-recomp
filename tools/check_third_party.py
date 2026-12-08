#!/usr/bin/env python3
"""check_third_party.py — deterministic local checks for docs/THIRD_PARTY.md.

Verifies only what has local evidence in this checkout, so the inventory in
docs/THIRD_PARTY.md cannot silently drift from the tree it describes:

  * vendored SoftFloat census: exactly 67 upstream files (59 .c + 7 headers +
    COPYING.txt) plus the 3 locally authored wrapper files;
  * every upstream file carries the "Release 3e" notice;
  * COPYING.txt carries the Regents of the University of California copyright
    notice (matched after whitespace normalisation — the notice is wrapped);
  * the include list in d2r_softfloat.c covers exactly the 59 upstream .c
    files (no missing, no stale);
  * the documented local license files exist: COPYING.txt and
    platform/apple/licenses/AbyssEngine-MIT.txt; the AbyssEngine copy is
    byte-compared against reference/AbyssEngine/LICENSE when that checkout is
    present on the machine;
  * the recorded pins: SDL3 `GIT_TAG release-3.4.20` in
    platform/apple/CMakeLists.txt, and the AbyssEngine reference HEAD equal to
    the pin recorded in the doc, when the reference checkout exists;
  * document references (.md/.txt) in the locally authored wrapper files
    resolve somewhere in the tree, except the one documented known-dangling
    pointer (README.d2r.md, explained in docs/THIRD_PARTY.md).

What this tool deliberately does NOT do: no network access, no downloads, and
no "unmodified upstream" assertion — byte-level identity with upstream
Release 3e is unverified here because no pristine copy exists on this machine
(docs/THIRD_PARTY.md, "Provenance gaps"). Nothing printed here is a legal
conclusion.

Known-dangling registry: a missing document referenced by a wrapper file is a
violation unless listed in KNOWN_DANGLING below. If a registered file later
appears, the reference simply resolves and the registry entry becomes inert
(the census reports it as an expected optional file).

Exit codes: 0 clean, 1 operational error, 2 violations found.
Stdlib only; output is deterministic (fixed order, no timestamps).
"""

from __future__ import annotations

import argparse
import hashlib
import re
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_VIOLATIONS = 2

DOC_REL = Path("docs/THIRD_PARTY.md")

SOFTFLOAT_REL = Path("third_party/softfloat")
SOFTFLOAT_LOCAL_FILES = ("platform.h", "d2r_softfloat.h", "d2r_softfloat.c")
SOFTFLOAT_UPSTREAM_HEADERS = (
    "internals.h",
    "opts-GCC.h",
    "primitives.h",
    "primitiveTypes.h",
    "softfloat.h",
    "softfloat_types.h",
    "specialize.h",
)
SOFTFLOAT_COPYING = "COPYING.txt"
EXPECTED_UPSTREAM_C_COUNT = 59
RELEASE_MARKER = "Release 3e"
LOCAL_MARKER = "Not part of the SoftFloat distribution"
REGENTS_NOTICE = (
    "Copyright 2011, 2012, 2013, 2014, 2015, 2016, 2017, 2018 "
    "The Regents of the University of California"
)

ABYSS_COPY_REL = Path("platform/apple/licenses/AbyssEngine-MIT.txt")
ABYSS_REF_REL = Path("reference/AbyssEngine")
ABYSS_PIN = "885eea067f0d41a4fb75de2e88b3704215859a58"
SDL3_CMAKE_REL = Path("platform/apple/CMakeLists.txt")
SDL3_PIN = "GIT_TAG release-3.4.20"

# basename -> (citing file, explanation). Missing files cited here are
# reported as [known] instead of failing; see module docstring.
KNOWN_DANGLING = {
    "README.d2r.md": (
        "third_party/softfloat/d2r_softfloat.c",
        "dangling pointer explained in docs/THIRD_PARTY.md (SoftFloat section); "
        "vendored tree owned by the fp80 task lineage, not edited by this tool",
    )
}

DOC_REF_RE = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]*\.(?:md|txt)\b")
INCLUDE_RE = re.compile(r'^\s*#include\s+"([^"]+)"', re.MULTILINE)


@dataclass
class Report:
    violations: int = 0
    known: int = 0
    skipped: int = 0
    passed: int = 0
    lines: list[str] = field(default_factory=list)

    def ok(self, msg: str) -> None:
        self.passed += 1
        self.lines.append(f"[ok] {msg}")

    def fail(self, msg: str) -> None:
        self.violations += 1
        self.lines.append(f"[FAIL] {msg}")

    def known_ref(self, msg: str) -> None:
        self.known += 1
        self.lines.append(f"[known] {msg}")

    def note(self, msg: str) -> None:
        self.lines.append(f"[note] {msg}")

    def skip(self, msg: str) -> None:
        self.skipped += 1
        self.lines.append(f"[skip] {msg}")


def sha256_of(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def norm_ws(text: str) -> str:
    return " ".join(text.split())


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def softfloat_files(root: Path) -> set[str]:
    return {p.name for p in (root / SOFTFLOAT_REL).iterdir() if p.is_file()}


def check_doc_exists(root: Path, rep: Report) -> None:
    doc = root / DOC_REL
    if doc.is_file():
        rep.ok(f"{DOC_REL} present (inventory the checks speak for)")
    else:
        rep.fail(f"{DOC_REL} missing — checker constants have no documented inventory")


def check_softfloat_census(root: Path, rep: Report) -> None:
    sdir = root / SOFTFLOAT_REL
    if not sdir.is_dir():
        rep.fail(f"{SOFTFLOAT_REL}/ missing — documented vendored tree absent")
        return
    names = softfloat_files(root)
    local = set(SOFTFLOAT_LOCAL_FILES)
    headers = set(SOFTFLOAT_UPSTREAM_HEADERS)
    upstream_c = {n for n in names if n.endswith(".c")} - local
    expected = local | headers | upstream_c | {SOFTFLOAT_COPYING}
    if SOFTFLOAT_COPYING not in names:
        rep.fail(f"{SOFTFLOAT_REL}/{SOFTFLOAT_COPYING} missing (documented license file)")
    unexpected = sorted(names - expected)
    optional = [n for n in unexpected if n in KNOWN_DANGLING]
    hard_unexpected = sorted(set(unexpected) - set(optional))
    if hard_unexpected:
        rep.fail(
            f"{SOFTFLOAT_REL}/ unexpected files not covered by docs/THIRD_PARTY.md: "
            + ", ".join(hard_unexpected)
        )
    for name in optional:
        rep.note(
            f"{SOFTFLOAT_REL}/{name} present — registry entry resolved; "
            "update the doc contents line"
        )
    missing_local = sorted(local - names)
    if missing_local:
        rep.fail(f"{SOFTFLOAT_REL}/ locally authored files missing: {', '.join(missing_local)}")
    missing_headers = sorted(headers - names)
    if missing_headers:
        rep.fail(f"{SOFTFLOAT_REL}/ documented upstream headers missing: {', '.join(missing_headers)}")
    if len(upstream_c) != EXPECTED_UPSTREAM_C_COUNT:
        rep.fail(
            f"{SOFTFLOAT_REL}/ upstream .c census drift: found {len(upstream_c)}, "
            f"doc records {EXPECTED_UPSTREAM_C_COUNT}"
        )
    else:
        rep.ok(
            f"census: {len(upstream_c)} upstream .c + {len(headers)} upstream headers + "
            f"{SOFTFLOAT_COPYING} + {len(local)} locally authored = {len(names)} files"
        )


def check_release_markers(root: Path, rep: Report) -> None:
    sdir = root / SOFTFLOAT_REL
    if not sdir.is_dir():
        return
    names = softfloat_files(root)
    local = set(SOFTFLOAT_LOCAL_FILES)
    registered = set(KNOWN_DANGLING)
    upstream = sorted(names - local - registered)
    lacking = [n for n in upstream if RELEASE_MARKER not in read_text(sdir / n)]
    if not upstream:
        return
    if lacking:
        rep.fail(
            f"{SOFTFLOAT_REL}/ files without the {RELEASE_MARKER!r} notice: {', '.join(lacking)}"
        )
    else:
        rep.ok(
            f"{RELEASE_MARKER!r} notice present in all {len(upstream)} vendored "
            "upstream files (incl. COPYING.txt)"
        )
    unmarked_local = [n for n in sorted(local) if n in names and LOCAL_MARKER not in read_text(sdir / n)]
    if unmarked_local:
        rep.fail(
            f"{SOFTFLOAT_REL}/ locally authored files without the self-identification "
            f"{LOCAL_MARKER!r}: {', '.join(unmarked_local)}"
        )
    else:
        rep.ok(f"all {len(local)} locally authored files self-identify {LOCAL_MARKER!r}")


def check_copying_notice(root: Path, rep: Report) -> None:
    copying = root / SOFTFLOAT_REL / SOFTFLOAT_COPYING
    if not copying.is_file():
        return
    text = norm_ws(read_text(copying))
    digest = sha256_of(copying)
    if REGENTS_NOTICE in text and RELEASE_MARKER in text:
        rep.ok(f"{SOFTFLOAT_REL}/{SOFTFLOAT_COPYING} carries the Regents notice "
               f"(sha256 {digest[:16]}…)")
    else:
        rep.fail(f"{SOFTFLOAT_REL}/{SOFTFLOAT_COPYING} notice drift (sha256 {digest[:16]}…)")


def check_include_list(root: Path, rep: Report) -> None:
    wrapper = root / SOFTFLOAT_REL / "d2r_softfloat.c"
    sdir = root / SOFTFLOAT_REL
    if not wrapper.is_file() or not sdir.is_dir():
        return
    included = set(INCLUDE_RE.findall(read_text(wrapper)))
    upstream_c = softfloat_files(root) - set(SOFTFLOAT_LOCAL_FILES)
    upstream_c = {n for n in upstream_c if n.endswith(".c")}
    missing = sorted(upstream_c - included)
    stale = sorted(included - upstream_c)
    if missing:
        rep.fail(f"d2r_softfloat.c include list missing: {', '.join(missing)}")
    if stale:
        rep.fail(f"d2r_softfloat.c includes files not in the directory: {', '.join(stale)}")
    if not missing and not stale:
        rep.ok(f"d2r_softfloat.c includes exactly the {len(upstream_c)} upstream .c files")


def check_document_references(root: Path, rep: Report) -> None:
    sdir = root / SOFTFLOAT_REL
    if not sdir.is_dir():
        return
    for name in SOFTFLOAT_LOCAL_FILES:
        path = sdir / name
        if not path.is_file():
            continue
        rel = f"{SOFTFLOAT_REL}/{name}"
        for token in sorted(set(DOC_REF_RE.findall(read_text(path)))):
            if (sdir / token).is_file() or (root / token).is_file():
                rep.ok(f"{rel} reference {token} resolves")
            elif token in KNOWN_DANGLING:
                rep.known_ref(
                    f"{rel} cites {token} — not in tree: {KNOWN_DANGLING[token][1]}"
                )
            else:
                rep.fail(f"{rel} cites {token} — no such file in the tree")


def check_license_files(root: Path, rep: Report) -> None:
    copying = root / SOFTFLOAT_REL / SOFTFLOAT_COPYING
    if copying.is_file():
        rep.ok(f"documented license file present: {SOFTFLOAT_REL}/{SOFTFLOAT_COPYING}")
    abyss_copy = root / ABYSS_COPY_REL
    if not abyss_copy.is_file():
        rep.fail(f"documented license file missing: {ABYSS_COPY_REL}")
        return
    rep.ok(f"documented license file present: {ABYSS_COPY_REL} "
           f"(sha256 {sha256_of(abyss_copy)[:16]}…)")
    upstream_license = root / ABYSS_REF_REL / "LICENSE"
    if not upstream_license.is_file():
        rep.skip(
            f"{ABYSS_REF_REL}/LICENSE absent — byte comparison of the AbyssEngine "
            "copy against upstream not possible on this machine"
        )
        return
    if sha256_of(abyss_copy) == sha256_of(upstream_license):
        rep.ok(f"{ABYSS_COPY_REL} byte-identical to {ABYSS_REF_REL}/LICENSE")
    else:
        rep.fail(
            f"{ABYSS_COPY_REL} drift vs {ABYSS_REF_REL}/LICENSE "
            f"(copy sha256 {sha256_of(abyss_copy)[:16]}…, "
            f"upstream sha256 {sha256_of(upstream_license)[:16]}…)"
        )


def git_head(repo: Path) -> str | None:
    try:
        proc = subprocess.run(
            ["git", "-C", str(repo), "rev-parse", "HEAD"],
            capture_output=True,
            check=True,
        )
    except (OSError, subprocess.CalledProcessError):
        return None
    return proc.stdout.decode("utf-8", "replace").strip()


def check_pins(root: Path, rep: Report) -> None:
    cmake = root / SDL3_CMAKE_REL
    if cmake.is_file():
        if SDL3_PIN in read_text(cmake):
            rep.ok(f"{SDL3_CMAKE_REL} pins SDL3: `{SDL3_PIN}`")
        else:
            rep.fail(f"{SDL3_CMAKE_REL} no longer pins `{SDL3_PIN}` — doc drift")
    else:
        rep.fail(f"{SDL3_CMAKE_REL} missing — documented SDL3 pin unverifiable")
    ref = root / ABYSS_REF_REL
    if not (ref / ".git").exists():
        rep.skip(f"{ABYSS_REF_REL} checkout absent — HEAD pin check skipped")
        return
    head = git_head(ref)
    if head is None:
        rep.skip(f"{ABYSS_REF_REL} present but git rev-parse failed — pin check skipped")
        return
    if head == ABYSS_PIN:
        rep.ok(f"{ABYSS_REF_REL} HEAD matches the documented pin {ABYSS_PIN[:12]}…")
    else:
        rep.fail(
            f"{ABYSS_REF_REL} HEAD {head[:12]}… drifted from documented pin {ABYSS_PIN[:12]}…"
        )


def run_checks(root: Path) -> Report:
    rep = Report()
    check_doc_exists(root, rep)
    check_softfloat_census(root, rep)
    check_release_markers(root, rep)
    check_copying_notice(root, rep)
    check_include_list(root, rep)
    check_document_references(root, rep)
    check_license_files(root, rep)
    check_pins(root, rep)
    return rep


def repo_root() -> Path:
    try:
        proc = subprocess.run(
            ["git", "rev-parse", "--show-toplevel"], capture_output=True, check=True
        )
        return Path(proc.stdout.decode("utf-8", "surrogateescape").strip())
    except (OSError, subprocess.CalledProcessError):
        return Path(__file__).resolve().parent.parent


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--root",
        type=Path,
        default=None,
        help="repository root to check (default: enclosing git checkout)",
    )
    args = parser.parse_args(argv)
    root = args.root.resolve() if args.root else repo_root()
    if not root.is_dir():
        sys.stderr.write(f"check_third_party: error: no such root: {root}\n")
        return EXIT_ERROR
    rep = run_checks(root)
    for line in rep.lines:
        print(line)
    tail = (
        f"{rep.passed} checks passed, {rep.violations} violation(s), "
        f"{rep.known} documented known-dangling reference(s), {rep.skipped} skipped"
    )
    if rep.violations:
        print(f"check_third_party: FAILED — {tail} (root: {root})")
        return EXIT_VIOLATIONS
    print(f"check_third_party: OK — {tail} (root: {root})")
    return EXIT_OK


if __name__ == "__main__":
    raise SystemExit(main())
