#!/usr/bin/env python3
"""check_doc_links.py — bounded local Markdown/code-doc link checker.

Local-only: never fetches anything. Links with a URL scheme (https:, mailto:,
...) are *skipped explicitly* (counted, by scheme), and links that resolve
into gitignored private evidence roots (build/, priv/, reference/, out/,
.git/, ghidra-proj*/) are *skipped explicitly* too — private evidence is
allowed to come and go. Everything else must exist in the working tree:

  * Markdown inline links  [text](target)  and images ![alt](target)
  * reference-style links  [text][id] / [id][]  with definitions  [id]: target
  * fragment-only links    [text](#anchor)      -> checked against ATX headings
  * targets with #fragment -> anchor checked against the target .md headings
    (GitHub-style slugs: lowercase, punctuation dropped, spaces -> '-')
  * code-doc references: .md filenames mentioned in C/H sources
    (catches dangling "see FOO.md" comments; Fences/inline code spans are
    stripped first so `[x](bits, w, h)` inside backticks is not a link).

Skipped by policy (never reported broken): fenced code blocks, inline code
spans, URL links, private-root targets, shortcut reference links ([id] with
no []/[]), home-relative (~) targets. Bounded: ignores the private roots,
skips files > --max-file-bytes and binary-looking files, stops at
--max-files. Deterministic: sorted walk, sorted report.

Exit codes: 0 = no broken links, 1 = operational error, 2 = broken
links/dangling code-doc references found. Stdlib only.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import urllib.parse
from pathlib import Path, PurePosixPath

# Gitignored roots (see .gitignore): links into these are private evidence.
PRIVATE_DIRS = {".git", "build", "priv", "reference", "out"}
PRIVATE_PREFIXES = ("ghidra-proj",)

MAX_FILES_DEFAULT = 20000
MAX_FILE_BYTES_DEFAULT = 4 << 20
BINARY_SNIFF = 8192

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_BROKEN = 2

MD_EXTS = {".md"}
CODE_EXTS = {".c", ".h"}

# [text](target "title") — target may be <angle-bracketed>
INLINE_LINK = re.compile(
    r"!?\[(?P<text>[^\]\n]*)\]\(\s*(?P<target><[^>\n]*>|[^)\n]*?)\s*\)"
)
# reference definition:  [id]: target "optional title"
REF_DEF = re.compile(r"^\s{0,3}\[(?P<id>[^\]]+)\]:\s+(?P<target><[^>\n]*>|\S+)(?:\s+[\"'(].*)?$")
# reference usage: [text][id] or collapsed [id][]
REF_USE = re.compile(r"\[(?P<text>[^\]]+)\]\[(?P<id>[^\]]*)\]")
# bare URL in text (autolink or pasted) — never a repo link
BARE_URL = re.compile(r"\bhttps?://|\bftp://|\bmailto:")
FENCE = re.compile(r"^\s{0,3}(```+|~~~+)")
ATX_HEADING = re.compile(r"^(#{1,6})\s+(?P<body>.*?)\s*#*\s*$")
# .md filename mentioned inside C/H sources
MD_MENTION = re.compile(
    r"(?<![\w./-])(?P<ref>[A-Za-z0-9_][A-Za-z0-9_.-]*(?:/[A-Za-z0-9_][A-Za-z0-9_.-]*)*\.md)(?![\w./-])"
)
URL_SCHEME = re.compile(r"^[A-Za-z][A-Za-z0-9+.-]{1,}:")


class Link:
    __slots__ = ("file", "line", "kind", "target", "note")

    def __init__(self, file: str, line: int, kind: str, target: str, note: str = "") -> None:
        self.file, self.line, self.kind, self.target, self.note = file, line, kind, target, note

    @property
    def where(self) -> str:
        return f"{self.file}:{self.line}"


def git_repo_root(explicit: str | None) -> Path:
    if explicit:
        root = Path(explicit).resolve()
        if not root.is_dir():
            raise SystemExit(f"check_doc_links: error: --root {explicit}: not a directory")
        return root
    proc = subprocess.run(
        ["git", "rev-parse", "--show-toplevel"], capture_output=True, check=False
    )
    if proc.returncode == 0:
        return Path(proc.stdout.decode("utf-8", "surrogateescape").strip()).resolve()
    return Path.cwd().resolve()


def is_private(rel: PurePosixPath) -> bool:
    return any(part in PRIVATE_DIRS or part.startswith(PRIVATE_PREFIXES) for part in rel.parts[:-1])


def walk_tree(root: Path, max_files: int, max_bytes: int) -> list[Path]:
    """Sorted working-tree files outside private roots, size/binary bounded."""
    out: list[Path] = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(
            d for d in dirnames if d not in PRIVATE_DIRS and not d.startswith(PRIVATE_PREFIXES)
        )
        for name in sorted(filenames):
            if len(out) >= max_files:
                sys.stderr.write(f"check_doc_links: file limit {max_files} reached, results partial\n")
                return out
            path = Path(dirpath) / name
            try:
                if path.stat().st_size > max_bytes:
                    continue
                with open(path, "rb") as fh:
                    if b"\0" in fh.read(BINARY_SNIFF):
                        continue
            except OSError:
                continue
            out.append(path)
    return out


def strip_inline_spans(line: str) -> str:
    """Remove `inline code` so bracketed text inside backticks is not a link."""
    prev = None
    while prev != line:
        prev = line
        line = re.sub(r"`[^`\n]*`", " ", line)
    return line


def slugify(heading: str) -> str:
    s = heading.strip().lower()
    s = re.sub(r"[^\w\- ]", "", s, flags=re.ASCII)  # drop punctuation, keep _ - space
    return s.replace(" ", "-")


def heading_slugs(md_text: str) -> set[str]:
    """GitHub-style slugs with duplicate -1/-2 suffixes; fences skipped."""
    slugs: list[str] = []
    in_fence = False
    fence_marker = ""
    for line in md_text.splitlines():
        f = FENCE.match(line)
        if f:
            marker = f.group(1)
            if not in_fence:
                in_fence, fence_marker = True, marker[0] * 3
            elif marker[0] == fence_marker[0]:
                in_fence = False
            continue
        if in_fence:
            continue
        m = ATX_HEADING.match(line)
        if m:
            slugs.append(slugify(m.group("body")))
    counts: dict[str, int] = {}
    out: set[str] = set()
    for base in slugs:
        n = counts.get(base, 0)
        counts[base] = n + 1
        out.add(base if n == 0 else f"{base}-{n}")
    return out


def classify_scheme(target: str) -> bool:
    return bool(URL_SCHEME.match(target))


def resolve_target(from_file: Path, root: Path, target: str) -> tuple[Path | None, str]:
    """Return (resolved path or None, fragment). None => unresolvable."""
    t = urllib.parse.unquote(target)
    if t.startswith("<") and t.endswith(">"):
        t = t[1:-1]
    frag = ""
    if "#" in t:
        t, frag = t.split("#", 1)
    if not t:
        return None, frag
    if t.startswith("~"):
        return None, frag  # home-relative: not a repo path
    if t.startswith("/"):
        base, t = root, t.lstrip("/")  # '/docs/x' = repository-root-relative
    else:
        base = from_file.parent
    try:
        return (base / t).resolve(), frag
    except OSError:
        return None, frag


class Checker:
    def __init__(self, root: Path) -> None:
        self.root = root
        self.files = 0
        self.md_files = 0
        self.code_files = 0
        self.links_total = 0
        self.ok: list[Link] = []
        self.broken: list[Link] = []
        self.skip_urls: list[Link] = []
        self.skip_private: list[Link] = []
        self.skip_external: list[Link] = []
        self.url_by_scheme: dict[str, int] = {}
        self._anchors_cache: dict[Path, set[str]] = {}

    def anchors_for(self, path: Path) -> set[str]:
        got = self._anchors_cache.get(path)
        if got is None:
            try:
                got = heading_slugs(path.read_text(encoding="utf-8", errors="replace"))
            except OSError:
                got = set()
            self._anchors_cache[path] = got
        return got

    def record(self, link: Link, state: str) -> None:
        if state == "ok":
            self.ok.append(link)
        elif state == "broken":
            self.broken.append(link)
        elif state == "url":
            self.skip_urls.append(link)
            scheme = link.target.split(":", 1)[0].lower()
            self.url_by_scheme[scheme] = self.url_by_scheme.get(scheme, 0) + 1
        elif state == "private":
            self.skip_private.append(link)
        elif state == "external":
            self.skip_external.append(link)

    # -- Markdown -------------------------------------------------------

    def check_md(self, path: Path, rel: str) -> None:
        self.md_files += 1
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError as exc:
            self.broken.append(Link(rel, 0, "read-error", str(exc)))
            return
        definitions: dict[str, tuple[str, int]] = {}
        pending_uses: list[tuple[str, str, int]] = []  # (label, id, line)
        in_fence = False
        fence_marker = ""
        for lineno, raw in enumerate(text.splitlines(), 1):
            f = FENCE.match(raw)
            if f:
                marker = f.group(1)
                if not in_fence:
                    in_fence, fence_marker = True, marker[0] * 3
                elif marker[0] == fence_marker[0]:
                    in_fence = False
                continue
            if in_fence:
                continue
            line = strip_inline_spans(raw)

            d = REF_DEF.match(line)
            if d:
                tgt = d.group("target").strip()
                definitions.setdefault(d.group("id").strip().lower(), (tgt, lineno))
                self._check_target(path, rel, lineno, tgt, "refdef")
                continue

            for m in INLINE_LINK.finditer(line):
                target = m.group("target").strip()
                self._check_target(path, rel, lineno, target, "inline")

            for m in REF_USE.finditer(line):
                label = m.group("text")
                ident = (m.group("id") or label).strip().lower()
                # `[32][256]`-style C array dims / pure-digit citations in prose
                # are not links; only wordy labels can be reference uses.
                if label.strip().isdigit() or ident.isdigit():
                    continue
                pending_uses.append((label, ident, lineno))

        for label, ident, lineno in pending_uses:
            if ident in definitions:
                self.links_total += 1
                def_target = definitions[ident][0]
                self.record(
                    Link(rel, lineno, "ref", def_target, note=f"reference [{label}]"), "ok"
                )
            else:
                self.links_total += 1
                self.broken.append(Link(rel, lineno, "ref", f"[{label}]", "undefined reference id"))

    def _check_target(self, path: Path, rel: str, lineno: int, target: str, kind: str) -> None:
        if not target:
            self.links_total += 1
            self.broken.append(Link(rel, lineno, kind, "", "empty target"))
            return
        if classify_scheme(target):
            self.links_total += 1
            self.record(Link(rel, lineno, kind, target), "url")
            return
        self.links_total += 1
        if BARE_URL.match(urllib.parse.unquote(target)):
            self.record(Link(rel, lineno, kind, target), "url")
            return
        resolved, frag = resolve_target(path, self.root, target)
        if resolved is None:
            if frag and not target.startswith("#"):
                self.broken.append(Link(rel, lineno, kind, target, "unresolvable path"))
            elif target.startswith("#"):
                if frag in self.anchors_for(path):
                    self.record(Link(rel, lineno, kind, target), "ok")
                else:
                    self.broken.append(Link(rel, lineno, kind, target, "missing anchor"))
            elif target.startswith("~"):
                self.record(Link(rel, lineno, kind, target), "external")  # home-relative
            else:
                self.broken.append(Link(rel, lineno, kind, target, "unresolvable path"))
            return
        if not resolved.is_relative_to(self.root):
            self.record(Link(rel, lineno, kind, target), "external")  # escapes repository
            return
        rel_resolved = PurePosixPath(resolved.relative_to(self.root).as_posix())
        if is_private(rel_resolved):
            self.record(Link(rel, lineno, kind, target), "private")
            return
        if not resolved.exists():
            self.broken.append(Link(rel, lineno, kind, target, "target does not exist"))
            return
        if frag:
            if resolved.suffix.lower() == ".md" and frag not in self.anchors_for(resolved):
                self.broken.append(Link(rel, lineno, kind, target, "missing anchor in target"))
                return
        self.record(Link(rel, lineno, kind, target), "ok")

    # -- C/H code-doc references ----------------------------------------

    def check_code(self, path: Path, rel: str, md_basenames: dict[str, list[str]]) -> None:
        self.code_files += 1
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            return
        for lineno, line in enumerate(text.splitlines(), 1):
            for m in MD_MENTION.finditer(line):
                ref = m.group("ref")
                self.links_total += 1
                resolved, _ = resolve_target(path, self.root, ref)
                if resolved is not None:
                    if not resolved.is_relative_to(self.root):
                        self.record(Link(rel, lineno, "code-doc", ref), "external")
                        continue
                    relr = PurePosixPath(resolved.relative_to(self.root).as_posix())
                    if is_private(relr):
                        self.record(Link(rel, lineno, "code-doc", ref), "private")
                        continue
                    if resolved.exists():
                        self.record(Link(rel, lineno, "code-doc", ref), "ok")
                        continue
                base = ref.rsplit("/", 1)[-1]
                if base in md_basenames:
                    self.record(Link(rel, lineno, "code-doc", ref), "ok")
                    continue
                self.broken.append(
                    Link(rel, lineno, "code-doc", ref, "dangling doc reference (no such .md)")
                )


def run(root: Path, max_files: int, max_bytes: int) -> Checker:
    ck = Checker(root)
    files = walk_tree(root, max_files, max_bytes)
    ck.files = len(files)
    md_basenames: dict[str, list[str]] = {}
    for p in files:
        if p.suffix.lower() in MD_EXTS:
            md_basenames.setdefault(p.name, []).append(p.name)
    for p in files:
        rel = p.relative_to(root).as_posix()
        if p.suffix.lower() in MD_EXTS:
            ck.check_md(p, rel)
        elif p.suffix.lower() in CODE_EXTS:
            ck.check_code(p, rel, md_basenames)
    return ck


def fmt_link(l: Link) -> str:
    note = f" — {l.note}" if l.note else ""
    return f"  {l.where}: ({l.target}){note}"


def print_report(ck: Checker) -> None:
    by_kind: dict[str, int] = {}
    for l in ck.ok:
        by_kind[l.kind] = by_kind.get(l.kind, 0) + 1
    kinds = ", ".join(f"{k}: {v}" for k, v in sorted(by_kind.items())) or "none"
    print(f"check_doc_links: root={ck.root}")
    print(
        f"scanned: {ck.files} files ({ck.md_files} markdown, {ck.code_files} C/H); "
        f"{ck.links_total} links/references checked"
    )
    print(
        f"ok: {len(ck.ok)} ({kinds})  broken: {len(ck.broken)}  "
        f"skipped URLs (no network, by policy): {len(ck.skip_urls)}  "
        f"skipped private evidence paths (gitignored, by policy): {len(ck.skip_private)}  "
        f"skipped outside-repository targets (by policy): {len(ck.skip_external)}"
    )
    if ck.url_by_scheme:
        schemes = ", ".join(f"{k}: {v}" for k, v in sorted(ck.url_by_scheme.items()))
        print(f"skipped URLs by scheme: {schemes}")
    if ck.skip_private:
        print("skipped private paths (explicit):")
        for l in sorted(set((l.where, l.target) for l in ck.skip_private)):
            print(f"  {l[0]}: ({l[1]})")
    if ck.skip_external:
        print("skipped outside-repository targets (explicit):")
        for l in sorted(set((l.where, l.target) for l in ck.skip_external)):
            print(f"  {l[0]}: ({l[1]})")
    if ck.broken:
        print("BROKEN:")
        for l in sorted(ck.broken, key=lambda x: (x.file, x.line, x.target)):
            print(fmt_link(l))
    else:
        print("check_doc_links: clean — no broken repository links (0 broken)")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Bounded local Markdown/code-doc link checker (never touches the network).",
        epilog="exit codes: 0 clean, 1 operational error, 2 broken links found",
    )
    ap.add_argument("--root", help="repository root (default: git toplevel, else cwd)")
    ap.add_argument("--max-files", type=int, default=MAX_FILES_DEFAULT)
    ap.add_argument("--max-file-bytes", type=int, default=MAX_FILE_BYTES_DEFAULT)
    args = ap.parse_args(argv)
    root = git_repo_root(args.root)
    ck = run(root, args.max_files, args.max_file_bytes)
    print_report(ck)
    if ck.broken:
        return EXIT_BROKEN
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
