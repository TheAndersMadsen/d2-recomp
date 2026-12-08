#!/usr/bin/env python3
"""shim_coverage.py — PE import table vs. d2r winshim coverage report.

Reads a PE32 image with pe.py's parser (library use), prints every
imported DLL!function (or ordinal) and marks which imports are
implemented in the Win32 shim header (matched by the d2r_<Name> naming
convention or an explicit `#define <Name> d2r_<Name>` alias), with
totals per DLL.

Also reports *dynamic imports*: DLL and API names that appear as strings
in the image (LoadLibrary/GetProcAddress pairs do not show up in the
import directory). API names are harvested from the export tables of any
PE files sitting next to the image (the 1.14b sidecar DLLs), plus the
image's own delay-import directory.

Usage:
    python3 shim_coverage.py <image.exe> [--header runtime/include/d2r/winshim.h]
                             [--no-strings]
"""
from __future__ import annotations

import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import PEImage, PEError, Import  # noqa: E402
from import_contracts import image_imports  # noqa: E402

DLL_RE = re.compile(r"([A-Za-z0-9_\-]{1,32}\.dll)", re.IGNORECASE)


def shim_names_from_header(path: str) -> set[str]:
    """Names implemented by the shim: `d2r_<Name>` declarations plus
    alias defines `#define <Name> d2r_<Name>`."""
    names: set[str] = set()
    with open(path, "r", encoding="utf-8") as fh:
        text = fh.read()
    for m in re.finditer(r"\bd2r_([A-Za-z_][A-Za-z0-9_]*)\s*\(", text):
        names.add(m.group(1))
    for m in re.finditer(r"^#define\s+([A-Za-z_][A-Za-z0-9_]*)\s+d2r_\w+",
                         text, re.MULTILINE):
        names.add(m.group(1))
    return names


def delay_imports(img: PEImage) -> list[Import]:
    """Use the shared x86 parser for directory 13 and RVA/legacy VA fields."""
    modules: dict[str, list[str | int]] = {}
    for dll, identifier, table in image_imports(img):
        if table == "delay":
            modules.setdefault(dll, []).append(identifier)
    return [Import(dll, identifiers) for dll, identifiers in modules.items()]


def sibling_export_names(pe_path: str) -> dict[str, set[str]]:
    """dll name (lowercased, basename) -> set of exported API names, for
    every parseable PE in the same directory as `pe_path`."""
    table: dict[str, set[str]] = {}
    folder = os.path.dirname(os.path.abspath(pe_path))
    for fn in os.listdir(folder):
        if not fn.lower().endswith((".dll", ".exe")):
            continue
        try:
            img = PEImage.from_file(os.path.join(folder, fn))
        except (PEError, struct.error, OSError):
            continue
        names = {e.name for e in img.exports() if e.name}
        if names:
            table[fn.lower()] = names
    return table


def printable_strings(data: bytes, min_len: int = 5) -> list[str]:
    out: list[str] = []
    cur: list[bytes] = []
    for b in data:
        if 32 <= b < 127:
            cur.append(bytes([b]))
        else:
            if len(cur) >= min_len:
                out.append(b"".join(cur).decode("latin-1"))
            cur = []
    if len(cur) >= min_len:
        out.append(b"".join(cur).decode("latin-1"))
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="winshim import coverage report")
    ap.add_argument("image", help="PE32 image (e.g. priv/game/1.14b/PC/Game.exe)")
    ap.add_argument("--header", action="append",
                    default=[os.path.join("runtime", "include", "d2r",
                                          "winshim.h"),
                             os.path.join("runtime", "include", "d2r",
                                          "teb.h")],
                    help="shim header(s) to derive the implemented set "
                         "from (repeatable)")
    ap.add_argument("--no-strings", action="store_true",
                    help="skip the dynamic-import string scan")
    args = ap.parse_args(argv)

    try:
        img = PEImage.from_file(args.image)
        static = img.imports()
        delayed = delay_imports(img)
    except (OSError, PEError, struct.error) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    implemented: set[str] = set()
    for hdr in args.header:
        implemented |= shim_names_from_header(hdr)

    print(f"image: {args.image}")
    print(f"shim headers: {', '.join(args.header)} "
          f"({len(implemented)} d2r_ names)")
    print()

    total = 0
    done = 0
    for mod in static + delayed:
        tag = "delay" if mod in delayed and mod not in static else "static"
        print(f"== {mod.dll} ({tag}) — {len(mod.thunks)} import(s)")
        n_ok = 0
        for thunk in mod.thunks:
            total += 1
            if isinstance(thunk, str):
                hit = thunk in implemented
            else:
                hit = False  # ordinal-only imports carry no name to match
            label = thunk if isinstance(thunk, str) else f"ordinal {thunk}"
            mark = "x" if hit else " "
            n_ok += 1 if hit else 0
            print(f"  [{mark}] {mod.dll}!{label}")
        done += n_ok
        print(f"  -- {mod.dll}: {n_ok}/{len(mod.thunks)} shimmed")
        print()

    print("== TOTALS ==")
    for mod in static:
        hits = sum(1 for t in mod.thunks if isinstance(t, str) and t in implemented)
        print(f"  {mod.dll:<16} {hits:>3}/{len(mod.thunks):<3} shimmed")
    if delayed:
        for mod in delayed:
            hits = sum(1 for t in mod.thunks
                       if isinstance(t, str) and t in implemented)
            print(f"  {mod.dll:<16} {hits:>3}/{len(mod.thunks):<3} shimmed (delay)")
    print(f"  {'TOTAL':<16} {done:>3}/{total:<3} shimmed "
          f"({100.0 * done / max(total, 1):.1f}%)")
    print()

    if not args.no_strings:
        print("== DYNAMIC IMPORTS (LoadLibrary/GetProcAddress candidates) ==")
        strings = printable_strings(img.data, min_len=5)
        # DLL name strings that are NOT in the static import table
        static_dlls = {m.dll.lower() for m in static}
        seen_dlls: dict[str, int] = {}
        for s in strings:
            m = DLL_RE.fullmatch(s.strip())
            if m:
                dll = m.group(1).lower()
                seen_dlls[dll] = seen_dlls.get(dll, 0) + 1
        extra = {d: c for d, c in seen_dlls.items() if d not in static_dlls}
        if extra:
            print("  DLL name strings not in the import table:")
            for dll in sorted(extra):
                print(f"    {dll} ({extra[dll]} occurrence(s))")
        else:
            print("  no extra DLL name strings beyond the import table")

        # API names: exports of sibling PEs that appear as strings in the
        # image — the GetProcAddress pattern
        sibs = sibling_export_names(args.image)
        own = os.path.basename(args.image).lower()
        sibs.pop(own, None)
        string_set = set(strings)
        print("  API names found as strings (from sibling PE exports):")
        any_hits = False
        for dll, names in sorted(sibs.items()):
            hits = sorted(n for n in names if n in string_set)
            # skip names already statically imported from that dll
            static_names = set()
            for m in static:
                if m.dll.lower() == dll:
                    static_names = {t for t in m.thunks if isinstance(t, str)}
            dynamic_only = [h for h in hits if h not in static_names]
            if dynamic_only:
                any_hits = True
                print(f"    {dll}: {', '.join(dynamic_only)}")
        if not any_hits:
            print("    (none)")
        print()

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
