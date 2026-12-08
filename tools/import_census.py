#!/usr/bin/env python3
"""import_census.py — classify the 1.14d Game.exe import surface against what
the d2r runtime actually binds.

Inputs (all read-only):
  * the PE image (default priv/game/1.14d/Game.exe), parsed with
    tools/recomp/pe.py — one import table entry per DLL, thunks by name or
    ordinal;
  * runtime/include/d2r/winshim.h — the alias section maps original Win32
    import names onto d2r_ symbols (#define <Name> d2r_<Name>);
  * runtime/src/*.c (production, *_test.c excluded) — every d2r_ identifier
    is treated as an available implementation name, and Win32-shaped string
    literals in the *_adapters.c registration tables as registered import
    names (the tables feed d2r_register_shim());
  * the explicit registrar modules (REGISTRAR_MODULES below) — production
    non-adapter files that build their own d2r_register_shim tables (e.g.
    runtime/src/kernel32_process_min.c); each contributes the names in its
    registration rows;
  * the deliberate stub lanes: socket_stub_adapters.c (WS2_32, name- and
    ordinal-keyed) and audio_stub_adapters.c (ddraw/binkw32/smackw32 rows,
    plus the deferred dsound/ijl11 ordinal rows);
  * metadata/win32-import-contracts.json — ABI catalogue status per
    (dll, symbol), used only to annotate MISSING names.

Classification per import, in precedence order:
  BOUND       name is aliased in winshim.h, has a d2r_ implementation, is
              registered by a production adapter table, or is registered by
              an explicit registrar module (REGISTRAR_MODULES);
  STUB-KNOWN  not bound, but appears in a stub source as a deliberate stub
              (matched DLL-aware; ordinals via the stub tables' ordinal rows);
  MISSING     neither (ordinal thunks that no stub table lists count here).

Honesty: this is a STATIC census. It says nothing about runtime call
frequency, and the BOUND set is deliberately DLL-agnostic for the
alias/implementation layers (a name registered for one DLL marks the same
name imported from another DLL as bound; the registered/stub layers are
DLL-aware where the sources record the DLL).

Usage:
    python3 tools/import_census.py            # human summary
    python3 tools/import_census.py --json     # deterministic JSON on stdout
    python3 tools/import_census.py --md       # sorted markdown on stdout
    python3 tools/import_census.py --image PATH [--json|--md]
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "recomp"))
from pe import PEImage, PEError  # noqa: E402

DEFAULT_IMAGE = ROOT / "priv" / "game" / "1.14d" / "Game.exe"
WINSHIM_H = ROOT / "runtime" / "include" / "d2r" / "winshim.h"
RUNTIME_SRC = ROOT / "runtime" / "src"
CONTRACTS_JSON = ROOT / "metadata" / "win32-import-contracts.json"

SOCKET_STUB_C = "socket_stub_adapters.c"
AUDIO_STUB_C = "audio_stub_adapters.c"
STUB_SOURCES = {SOCKET_STUB_C, AUDIO_STUB_C}

# Registrar modules: production non-adapter files that register shim
# bindings through their own d2r_register_shim tables (repo-root-relative).
# The *_adapters.c glob cannot see these — e.g. kernel32_process_min.c
# binds CreateProcessA/FatalAppExitA/FlushInstructionCache/
# ReadProcessMemory but its file name matches no scan assumption — and
# future lanes may register from other non-adapter files. Each listed file
# contributes the names in its REGISTRATION rows, detected by the house row
# shape  {"dll", "Name", <nargs>, ...}  or the macro-row form
# E("dll", "Name", <nargs>, ...)  (see REGISTRAR_ROW): two string fields
# followed by an integer. The integer (the stdcall dword count) is exactly
# what a deferred/inventory row in the same file lacks —
# {"dll", "Name", "reason"} — so deliberate non-registrations never count
# as bindings. Keep this list in sync with the production
# d2r_register_shim callers outside *_adapters.c.
REGISTRAR_MODULES = ["runtime/src/kernel32_process_min.c"]

# C string literal: quotes, escapes (\\, \", ...) allowed, no raw newline.
C_STRING = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
# Win32-API-shaped import name: C identifier, optional stdcall @N decoration.
API_NAME = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)(@[0-9]+)?$")
# winshim.h alias section: #define <Win32Name> d2r_<Target> (continuations joined).
ALIAS_DEF = re.compile(r"^#define\s+([A-Za-z_]\w*)\s+d2r_([A-Za-z_]\w*)\s*$")
ALIAS_SECTION = re.compile(
    r"#ifndef D2R_NO_WIN32_ALIASES(.*?)#endif /\* D2R_NO_WIN32_ALIASES \*/",
    re.S,
)
D2R_SYMBOL = re.compile(r"\bd2r_([A-Za-z_]\w*)")
SOCKET_ROW = re.compile(r"\{\s*(\d+),\s*\"([A-Za-z_]\w*)\"")
AUDIO_XROW = re.compile(r"X\(\w+,\s*\"([^\"]+)\",\s*\"([^\"]+)\"")
AUDIO_DLL_NAME = re.compile(r"\{\s*\"([\w.]+\.dll)\"\s*,\s*\"([A-Za-z_]\w*)\"")
AUDIO_DEFERRED = re.compile(r"\{\s*\"([\w.]+\.dll)\"\s*,\s*(\d+)\s*,")

# Token-pasted registration rows: ROW(Name, nargs) — the name becomes a
# string via #n, so no literal exists to scan (import_gap_adapters.c).
TOKEN_ROW = re.compile(r"\bROW\(\s*([A-Za-z_]\w*)")

# Registrar-module registration row: ("dll", "Name", <nargs>, ...) — either
# brace-initialised ({"KERNEL32.dll", "CreateProcessA", 10, ...}) or the
# macro-row form (E("KERNEL32.dll", "CreateProcessA", 10, sh_...)). The
# numeric third field separates a registration from the deferred/inventory
# rows ({dll, name, "reason"}) in the same file.
REGISTRAR_ROW = re.compile(
    r'(?:\{|\bE\()\s*"([\w.]+)"\s*,\s*"([A-Za-z_]\w*)"\s*,\s*\d+\s*,')

# String literals in adapter files that are data values, not import names
# (locale tables, diagnostics, product strings). Lower-case denylist.
NON_NAME_LITERALS = {
    "absent", "am", "april", "aug", "august", "d2r_audio", "d2recomp",
    "dec", "december", "diablo2srv", "d2r_winsock_mode", "en", "english",
    "enu", "feb", "february", "handled", "jan", "january", "jul", "july",
    "jun", "june", "mar", "march", "may", "message", "mon", "monday",
    "no", "nov", "november", "ntfs", "oct", "october", "offline", "pm",
    "real", "running", "sat", "saturday", "sep", "september", "sun",
    "sunday", "thu", "thursday", "tue", "tuesday", "us", "usa", "usd",
    "wed", "wednesday",
}

BOUND, STUB, MISSING = "BOUND", "STUB-KNOWN", "MISSING"


def norm_dll(dll: str) -> str:
    """Case-insensitive DLL identity for cross-source matching."""
    return dll.strip().lower()


def c_literals(text: str) -> list[str]:
    """Unescaped contents of every C string literal in `text`."""
    out = []
    for m in C_STRING.finditer(text):
        raw = m.group(1)
        out.append(re.sub(r"\\(.)", r"\1", raw))
    return out


def extract_aliases_text(text: str) -> dict[str, str]:
    """Parse the winshim.h alias section out of header text: Win32 name ->
    d2r_ target. Continuation lines are joined; non-d2r defines are ignored."""
    section = ALIAS_SECTION.search(text)
    if not section:
        raise ValueError("alias section (#ifndef D2R_NO_WIN32_ALIASES) not found")
    joined = section.group(1).replace("\\\n", " ")
    aliases: dict[str, str] = {}
    for line in joined.splitlines():
        m = ALIAS_DEF.match(line.strip())
        if m:
            aliases[m.group(1)] = m.group(2)
    return aliases


def extract_aliases(winshim_path: Path) -> dict[str, str]:
    return extract_aliases_text(winshim_path.read_text())


def extract_impl_names(src_dir: Path) -> set[str]:
    """Every d2r_<Name> identifier in production runtime sources."""
    names: set[str] = set()
    for path in sorted(src_dir.glob("*.c")):
        if path.name.endswith("_test.c"):
            continue  # test-only registrations are not production bindings
        names |= set(D2R_SYMBOL.findall(path.read_text()))
    return names


def extract_registered_names(src_dir: Path) -> set[str]:
    """Win32-shaped string literals in the production adapter registration
    tables (files that feed d2r_register_shim), plus token-pasted ROW(Name,
    ...) rows. Stub files are excluded here; they are scanned by
    extract_stubs instead."""
    names: set[str] = set()
    for path in sorted(src_dir.glob("*_adapters.c")):
        if path.name in STUB_SOURCES:
            continue
        text = path.read_text()
        for lit in c_literals(text):
            if API_NAME.match(lit) and lit.lower() not in NON_NAME_LITERALS:
                names.add(lit)
        for name in TOKEN_ROW.findall(text):
            names.add(name)
    return names


def extract_registrar_names(
        modules: list[str | Path] | None = None) -> set[str]:
    """Import names registered by the explicit registrar modules
    (REGISTRAR_MODULES by default; entries are repo-root-relative, absolute
    paths pass through for tests). Detection reuses the adapter name
    analysis — only Win32-shaped identifiers (API_NAME, never in
    NON_NAME_LITERALS) count — applied to the registration rows matched by
    REGISTRAR_ROW, so a registrar file's deferred/inventory tables stay out
    of the BOUND set. Missing files are skipped silently: a registrar that
    has not landed yet must not fail the census."""
    names: set[str] = set()
    for entry in (REGISTRAR_MODULES if modules is None else modules):
        path = Path(entry)
        if not path.is_absolute():
            path = ROOT / path
        if not path.exists():
            continue
        text = path.read_text()
        for _dll, name in REGISTRAR_ROW.findall(text):
            if API_NAME.match(name) and name.lower() not in NON_NAME_LITERALS:
                names.add(name)
    return names


@dataclass
class StubTables:
    """Deliberate stubs, DLL-aware. names: name -> dlls; ordinals maps
    (dll, ordinal) -> name (empty string when the stub row is ordinal-only)."""
    names: dict[str, set[str]] = field(default_factory=dict)
    ordinals: dict[tuple[str, int], str] = field(default_factory=dict)


def extract_stubs(src_dir: Path) -> StubTables:
    stubs = StubTables()
    socket = src_dir / SOCKET_STUB_C
    if socket.exists():
        for ordinal, name in SOCKET_ROW.findall(socket.read_text()):
            stubs.names.setdefault(name, set()).add("ws2_32.dll")
            stubs.ordinals[("ws2_32.dll", int(ordinal))] = name
    audio = src_dir / AUDIO_STUB_C
    if audio.exists():
        text = audio.read_text()
        for dll, name in AUDIO_XROW.findall(text):
            stubs.names.setdefault(name, set()).add(norm_dll(dll))
        for dll, name in AUDIO_DLL_NAME.findall(text):
            stubs.names.setdefault(name, set()).add(norm_dll(dll))
        for dll, ordinal in AUDIO_DEFERRED.findall(text):
            stubs.ordinals[(norm_dll(dll), int(ordinal))] = ""
    return stubs


def load_contract_status(contracts_path: Path) -> dict[tuple[str, str], str]:
    """(dll, symbol) -> status from the ABI catalogue; empty when absent.
    Ordinal-keyed catalogue rows (no symbol) are stored as "#<ordinal>"."""
    if not contracts_path.exists():
        return {}
    data = json.loads(contracts_path.read_text())
    out: dict[tuple[str, str], str] = {}
    for c in data.get("contracts", []):
        symbol = c.get("symbol") or (
            f"#{c['ordinal']}" if c.get("ordinal") is not None else None)
        if symbol:
            out[(norm_dll(c["dll"]), symbol)] = c.get("status", "")
    return out


@dataclass
class BoundTables:
    """name -> mechanism set, where mechanism is one of
    'alias' (winshim.h #define), 'impl' (d2r_ symbol in production sources),
    'registered' (adapter-table literal), 'registrar' (explicit registrar
    module's registration rows, REGISTRAR_MODULES)."""
    mechanisms: dict[str, set[str]] = field(default_factory=dict)

    def add(self, name: str, mechanism: str) -> None:
        self.mechanisms.setdefault(name, set()).add(mechanism)

    def has(self, name: str) -> bool:
        return name in self.mechanisms


def build_bound_tables(src_dir: Path, winshim_path: Path) -> BoundTables:
    bound = BoundTables()
    for name in extract_impl_names(src_dir):
        bound.add(name, "impl")
    for name in extract_registered_names(src_dir):
        bound.add(name, "registered")
    for name in extract_registrar_names():
        bound.add(name, "registrar")
    for name, target in extract_aliases(winshim_path).items():
        bound.add(name, "alias")  # macro surface: binds even without an impl
        _ = target
    return bound


@dataclass
class ImportRecord:
    dll: str
    name: str | None   # None for ordinal thunks
    ordinal: int | None
    classification: str
    mechanisms: list[str] = field(default_factory=list)
    stub_name_hint: str | None = None   # stub-table name for an ordinal import
    contract_status: str | None = None  # ABI catalogue status for MISSING


@dataclass
class Census:
    image: str
    records: list[ImportRecord]
    dll_order: list[str]  # import-table order (original casing)

    def per_dll(self) -> dict[str, dict[str, int]]:
        out: dict[str, dict[str, int]] = {}
        for rec in self.records:
            row = out.setdefault(
                rec.dll,
                {"imported": 0, "bound": 0, "stub_known": 0, "missing": 0},
            )
            row["imported"] += 1
            if rec.classification == BOUND:
                row["bound"] += 1
            elif rec.classification == STUB:
                row["stub_known"] += 1
            else:
                row["missing"] += 1
        return out

    def totals(self) -> dict[str, object]:
        n = len(self.records)
        bound = sum(1 for r in self.records if r.classification == BOUND)
        stub = sum(1 for r in self.records if r.classification == STUB)
        missing = sum(1 for r in self.records if r.classification == MISSING)
        return {
            "imports": n,
            "bound": bound,
            "stub_known": stub,
            "missing": missing,
            "bound_pct": round(100.0 * bound / n, 1) if n else 0.0,
            "known_pct": round(100.0 * (bound + stub) / n, 1) if n else 0.0,
        }

    def missing_records(self) -> list[ImportRecord]:
        return [r for r in self.records if r.classification == MISSING]

    def summary_line(self) -> str:
        t = self.totals()
        return (f"{t['bound']}/{t['imports']} imports bound "
                f"({t['bound_pct']}%) | stub-known {t['stub_known']} | "
                f"missing {t['missing']}")


def classify_imports(
    image: PEImage,
    bound: BoundTables,
    stubs: StubTables,
    contracts: dict[tuple[str, str], str],
) -> Census:
    records: list[ImportRecord] = []
    dll_order: list[str] = []
    for module in image.imports():
        dll_norm = norm_dll(module.dll)
        if module.dll not in dll_order:
            dll_order.append(module.dll)
        for thunk in module.thunks:
            if isinstance(thunk, int):
                hint = stubs.ordinals.get((dll_norm, thunk))
                cat = contracts.get((dll_norm, f"#{thunk}"))
                if hint is not None:
                    records.append(ImportRecord(
                        dll=module.dll, name=None, ordinal=thunk,
                        classification=STUB,
                        mechanisms=["ordinal-stub"],
                        stub_name_hint=hint or None,
                        contract_status=cat,
                    ))
                else:
                    records.append(ImportRecord(
                        dll=module.dll, name=None, ordinal=thunk,
                        classification=MISSING,
                        mechanisms=["ordinal-unmatched"],
                        contract_status=cat,
                    ))
                continue
            name = thunk
            mechs = sorted(bound.mechanisms.get(name, ()))
            if mechs:
                records.append(ImportRecord(
                    dll=module.dll, name=name, ordinal=None,
                    classification=BOUND, mechanisms=mechs,
                ))
                continue
            if dll_norm in {norm_dll(d) for d in stubs.names.get(name, ())}:
                records.append(ImportRecord(
                    dll=module.dll, name=name, ordinal=None,
                    classification=STUB, mechanisms=["stub"],
                ))
                continue
            records.append(ImportRecord(
                dll=module.dll, name=name, ordinal=None,
                classification=MISSING,
                contract_status=contracts.get((dll_norm, name)),
            ))
    return Census(image="", records=records, dll_order=dll_order)


def run_census(image_path: Path) -> Census:
    if not image_path.exists():
        raise SystemExit(f"error: image not found: {image_path}")
    try:
        image = PEImage.from_file(str(image_path))
    except (OSError, PEError) as exc:
        raise SystemExit(f"error: cannot parse {image_path}: {exc}")
    bound = build_bound_tables(RUNTIME_SRC, WINSHIM_H)
    stubs = extract_stubs(RUNTIME_SRC)
    contracts = load_contract_status(CONTRACTS_JSON)
    census = classify_imports(image, bound, stubs, contracts)
    census.image = str(image_path)
    return census


def to_json(census: Census) -> str:
    per_dll = census.per_dll()
    missing = []
    for rec in census.missing_records():
        missing.append({
            "dll": rec.dll,
            "name": rec.name,
            "ordinal": rec.ordinal,
            "contract_status": rec.contract_status,
            "mechanisms": rec.mechanisms,
        })
    stubs = []
    for rec in census.records:
        if rec.classification == STUB:
            stubs.append({
                "dll": rec.dll,
                "name": rec.name,
                "ordinal": rec.ordinal,
                "name_hint": rec.stub_name_hint,
                "mechanisms": rec.mechanisms,
            })
    payload = {
        "image": census.image,
        "tool": "tools/import_census.py",
        "totals": census.totals(),
        "per_dll": [
            {"dll": dll, **per_dll[dll]} for dll in sorted(per_dll)
        ],
        "missing": sorted(missing, key=lambda r: (r["dll"], str(r["name"]))),
        "stub_known": sorted(
            stubs, key=lambda r: (r["dll"], str(r["name"]), r["ordinal"] or 0)
        ),
        "notes": [
            "static classification only; runtime call frequency is unknown",
            "BOUND is DLL-agnostic for alias/impl layers; stub layers are "
            "DLL-aware",
            "registrar modules (REGISTRAR_MODULES in the tool) contribute "
            "their registration rows as the 'registrar' mechanism; their "
            "deferred/inventory rows are not bindings",
            "ordinal stubs: ws2_32 names come from the socket stub table; "
            "dsound/ijl11 deferred rows carry no names",
        ],
    }
    return json.dumps(payload, indent=2, sort_keys=True)


def to_md(census: Census) -> str:
    per_dll = census.per_dll()
    t = census.totals()
    lines = [
        f"# Import census — `{census.image}`",
        "",
        f"**{t['bound']}/{t['imports']} imports bound ({t['bound_pct']}%)"
        f" · stub-known {t['stub_known']} · missing {t['missing']}**",
        "",
        "| DLL | imported | bound | stub-known | missing |",
        "|---|---:|---:|---:|---:|",
    ]
    for dll in sorted(per_dll):
        row = per_dll[dll]
        lines.append(
            f"| {dll} | {row['imported']} | {row['bound']} | "
            f"{row['stub_known']} | {row['missing']} |"
        )
    lines += [
        "",
        f"Total: {t['imports']} imports · bound {t['bound']} "
        f"({t['bound_pct']}%) · stub-known {t['stub_known']} · "
        f"missing {t['missing']} · bound+stub {t['known_pct']}% known.",
        "",
        "## STUB-KNOWN imports",
        "",
        "| DLL | name / ordinal | via |",
        "|---|---|---|",
    ]
    for rec in sorted(
        (r for r in census.records if r.classification == STUB),
        key=lambda r: (r.dll, r.name or "", r.ordinal or 0),
    ):
        what = rec.name or (f"#{rec.ordinal}" + (f" ({rec.stub_name_hint})"
                                                 if rec.stub_name_hint else ""))
        lines.append(f"| {rec.dll} | {what} | {', '.join(rec.mechanisms)} |")
    lines += ["", "## MISSING imports", "",
              "| DLL | name | ABI catalogue |", "|---|---|---|"]
    for rec in census.missing_records():
        name = rec.name or f"#{rec.ordinal}"
        status = rec.contract_status or "-"
        lines.append(f"| {rec.dll} | {name} | {status} |")
    lines += [
        "",
        "Static classification only — no runtime call-frequency evidence.",
    ]
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="classify Game.exe imports vs runtime bindings")
    ap.add_argument("--image", default=str(DEFAULT_IMAGE),
                    help="PE image to census (default: 1.14d Game.exe)")
    out = ap.add_mutually_exclusive_group()
    out.add_argument("--json", action="store_true",
                     help="deterministic JSON on stdout")
    out.add_argument("--md", action="store_true",
                     help="sorted markdown on stdout")
    args = ap.parse_args(argv)

    census = run_census(Path(args.image))
    if args.json:
        print(to_json(census))
    elif args.md:
        print(to_md(census), end="")
    else:
        for dll in census.dll_order:
            row = census.per_dll()[dll]
            print(f"{dll:<14} imported {row['imported']:>3}  bound "
                  f"{row['bound']:>3}  stub {row['stub_known']:>2}  "
                  f"missing {row['missing']:>2}")
        print()
        print(census.summary_line())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
