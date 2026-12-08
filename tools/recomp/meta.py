#!/usr/bin/env python3
"""meta.py — per-module manifest system for d2-recomp.

The manifest (TOML) is the contract between the reversing fleet and the lifter:
which functions exist, their names and calling conventions, which exports are
reimplemented natively (`shim`), which functions to skip/trap, and jump-table
hints. It is bootstrapped from a Ghidra export JSON (see
docs/reversing/PIPELINE.md), curated by hand during RE, and re-merged after
fresh analysis without clobbering curated fields.

Subcommands:
    init     <module.json> [-o out.toml] [--sha256 H] [--entry-rva RVA]
    stats    <manifest.toml>
    merge    <manifest.toml> <module.json>
    validate <manifest.toml>

Stdlib only (tomllib for reads; a hand-rolled deterministic emitter for
writes). All addresses in manifests are RVAs — offsets from `image_base`.
Schema reference: docs/reversing/METADATA.md.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

CONVENTIONS = {"__cdecl", "__stdcall", "__fastcall", "__thiscall", "unknown"}
ANNOTATIONS = {"shim", "skip", "rename", "thunk_only"}
# Where a `shim = true` export may point. Extend per module via
# [module] shim_targets = [...] — validate() unions both sets.
KNOWN_SHIM_TARGETS = {
    "metal_video",     # D2GFX/D2DDraw/D2D3D/D2Glide -> Metal driver
    "core_audio",      # D2Sound -> CoreAudio/SDL3 mixer
    "ffmpeg_bink",     # BinkW32.dll -> FFmpeg
    "ffmpeg_smack",    # SmackW32.dll -> FFmpeg
    "libjpeg",         # ijl11/ijl15 -> libjpeg-turbo
    "winshim",         # Win32 kernel/user/gdi surface -> runtime/winshim
    "net_native",      # D2Net/TCP transport -> native sockets
}
# Ghidra-generated names: treated as un-curated by merge (fresh analysis wins).
DEFAULT_NAME_PATTERNS = [
    re.compile(r"^FUN_[0-9A-Fa-f]{6,16}$"),
    re.compile(r"^thunk_FUN_[0-9A-Fa-f]{6,16}$"),
    re.compile(r"^thunk_"),
    re.compile(r"^Ordinal_\d+$"),
    re.compile(r"^Unnamed\d*$"),
    re.compile(r"^FID_conflict:"),
    re.compile(r"^entry$"),
]
DEFAULT_CONVENTION = "__cdecl"
ORDINAL_SYNTH_BASE = 1000  # synthesized ordinals start here; 1..999 look real


class MetaError(ValueError):
    """Raised for malformed manifests or exports."""


def is_default_name(name: str) -> bool:
    return any(p.match(name) for p in DEFAULT_NAME_PATTERNS)


@dataclass
class Module:
    name: str
    kind: str                     # "exe" | "dll"
    sha256: str = ""
    image_base: int = 0
    entry_rva: int = 0
    image_size: int = 0           # optional extra: max in-bounds RVA
    shim_targets: list[str] = field(default_factory=list)


@dataclass
class Export:
    name: str
    ordinal: int
    rva: int
    convention: str = DEFAULT_CONVENTION
    shim: bool = False
    target: str = ""              # required when shim
    aliases: list[str] = field(default_factory=list)
    ghidra_name: str = ""         # set by merge when it differs from `name`


@dataclass
class Function:
    entry: int                    # RVA
    name: str
    convention: str = DEFAULT_CONVENTION
    annotate: str = ""            # "" | shim | skip | rename | thunk_only
    ghidra_name: str = ""         # set by merge when it differs from `name`


@dataclass
class KnownGlobal:
    name: str
    rva: int
    size: int = 0
    comment: str = ""


@dataclass
class JumpTable:
    site: int                     # RVA of the dispatch site
    targets: list[int] = field(default_factory=list)


@dataclass
class Manifest:
    module: Module
    exports: list[Export] = field(default_factory=list)
    functions: list[Function] = field(default_factory=list)
    known_globals: list[KnownGlobal] = field(default_factory=list)
    jumptables: list[JumpTable] = field(default_factory=list)
    source: str = ""              # basename of the JSON that seeded it


# --------------------------------------------------------------------------
# Ghidra export JSON -> Manifest
# --------------------------------------------------------------------------

def _export_rows(meta: dict, base: int) -> list[Export]:
    """Collapse the JSON name list into one row per exported address.

    Real ordinals are recovered from `Ordinal_N` aliases at the same address
    (Ghidra names ordinal-only exports that way). Exports with no such sibling
    get a clearly-synthetic ordinal >= ORDINAL_SYNTH_BASE, assigned in address
    order, so nothing fake looks real. Primary name: the named export, else
    Ordinal_N; remaining names become aliases.
    """
    by_rva: dict[int, list[str]] = {}
    for e in meta.get("exports", []):
        by_rva.setdefault(int(e["address"]) - base, []).append(str(e["name"]))
    known_ord: dict[int, int] = {}
    for rva, names in by_rva.items():
        for n in names:
            m = re.fullmatch(r"Ordinal_(\d+)", n)
            if m:
                known_ord[rva] = int(m.group(1))
    synth = ORDINAL_SYNTH_BASE
    rows: list[Export] = []
    for rva in sorted(by_rva):
        names = by_rva[rva]
        primary = next((n for n in names if not is_default_name(n)),
                       names[0])
        aliases = sorted(set(names) - {primary})
        if rva in known_ord:
            ordinal = known_ord[rva]
        else:
            ordinal = synth
            synth += 1
        fn = _function_at(meta, base, rva)
        rows.append(Export(name=primary, ordinal=ordinal, rva=rva,
                           convention=(fn or {}).get("calling_convention",
                                                     DEFAULT_CONVENTION)
                           or DEFAULT_CONVENTION,
                           aliases=aliases))
    return rows


def _function_at(meta: dict, base: int, rva: int) -> dict | None:
    """Function record at a given RVA (meta stores VAs)."""
    for f in meta.get("functions", []):
        if int(f["entry"]) - base == rva:
            return f
    return None


def _function_rows(meta: dict, base: int) -> list[Function]:
    """One row per unique entry (RVA = VA - image_base). Ghidra thunks can
    duplicate real functions; the non-thunk record wins, thunk-only entries
    keep their thunk name."""
    by_entry: dict[int, dict] = {}
    for f in meta.get("functions", []):
        entry = int(f["entry"]) - base
        cur = by_entry.get(entry)
        if cur is None or (cur.get("is_thunk") and not f.get("is_thunk")):
            by_entry[entry] = f
    rows = []
    for entry in sorted(by_entry):
        f = by_entry[entry]
        rows.append(Function(entry=entry,
                             name=str(f["name"]),
                             convention=str(f.get("calling_convention")
                                            or DEFAULT_CONVENTION)))
    return rows


def manifest_from_json(meta: dict, source: str = "", sha256: str = "",
                       entry_rva: int | None = None) -> Manifest:
    for key in ("binary", "image_base", "functions", "exports"):
        if key not in meta:
            raise MetaError(f"export JSON missing required key {key!r}")
    base = int(meta["image_base"])
    if entry_rva is None:
        entry_rva = 0  # export JSON carries no entry point; set via --entry-rva
    size = _image_size(meta, base)
    return Manifest(
        module=Module(name=str(meta["binary"]),
                      kind="exe" if meta["binary"].lower().endswith(".exe")
                      else "dll",
                      sha256=sha256,
                      image_base=base,
                      entry_rva=entry_rva,
                      image_size=size),
        exports=_export_rows(meta, base),
        functions=_function_rows(meta, base),
        source=source,
    )


def _image_size(meta: dict, base: int) -> int:
    """Span of sections that plausibly belong to the image. Ghidra also dumps
    external/type tables (e.g. `tdb` near 0xFFFD9000) which must not count."""
    end = 0
    for s in meta.get("sections", []):
        start, stop = int(s["start"]), int(s["end"])
        if base <= start < base + 0x10000000 and stop > start:
            end = max(end, stop - base)
    return end


def load_json(path: str) -> dict:
    with open(path, "rb") as fh:
        return json.load(fh)


# --------------------------------------------------------------------------
# TOML read / write (deterministic emitter — no third-party deps)
# --------------------------------------------------------------------------

def manifest_from_toml(path: str) -> Manifest:
    with open(path, "rb") as fh:
        raw = tomllib.load(fh)
    mod = raw.get("module")
    if not isinstance(mod, dict):
        raise MetaError("manifest has no [module] table")
    m = Module(name=str(mod.get("name", "")),
               kind=str(mod.get("kind", "")),
               sha256=str(mod.get("sha256", "")),
               image_base=int(mod.get("image_base", 0)),
               entry_rva=int(mod.get("entry_rva", 0)),
               image_size=int(mod.get("image_size", 0)),
               shim_targets=[str(t) for t in mod.get("shim_targets", [])])
    man = Manifest(module=m, source=str(mod.get("source", "")))
    for e in raw.get("export", []):
        man.exports.append(Export(
            name=str(e["name"]), ordinal=int(e.get("ordinal", 0)),
            rva=int(e["rva"]),
            convention=str(e.get("convention", DEFAULT_CONVENTION)),
            shim=bool(e.get("shim", False)), target=str(e.get("target", "")),
            aliases=[str(a) for a in e.get("aliases", [])],
            ghidra_name=str(e.get("ghidra_name", ""))))
    for f in raw.get("function", []):
        man.functions.append(Function(
            entry=int(f["entry"]), name=str(f["name"]),
            convention=str(f.get("convention", DEFAULT_CONVENTION)),
            annotate=str(f.get("annotate", "")),
            ghidra_name=str(f.get("ghidra_name", ""))))
    for g in raw.get("known_global", []):
        man.known_globals.append(KnownGlobal(
            name=str(g["name"]), rva=int(g["rva"]),
            size=int(g.get("size", 0)), comment=str(g.get("comment", ""))))
    for j in raw.get("jumptables", []):
        man.jumptables.append(JumpTable(
            site=int(j["site"]),
            targets=[int(t) for t in j.get("targets", [])]))
    return man


def _toml_str(s: str) -> str:
    out = s.replace("\\", "\\\\").replace('"', '\\"')
    out = out.replace("\t", "\\t").replace("\n", "\\n").replace("\r", "\\r")
    return f'"{out}"'


def _hex(v: int) -> str:
    return f"0x{v:x}"


def _kv(key: str, val: str) -> str:
    return f"{key} = {val}"


def _row(lines: list[str], header: str, pairs) -> None:
    lines.append(header)
    for item in pairs:
        lines.append(_kv(*item) if isinstance(item, tuple) else item)
    lines.append("")


def dump(man: Manifest) -> str:
    """Render the manifest as canonical, sorted, stable TOML. Same manifest
    always yields byte-identical output, so git diffs show only real edits."""
    mod = man.module
    st = compute_stats(man)
    lines: list[str] = [
        f"# d2-recomp module manifest — {mod.name}",
        f"# Seeded by tools/recomp/meta.py from {man.source or 'unknown'};"
        " curated fields survive `merge`.",
        "# Schema: docs/reversing/METADATA.md. All addresses are RVAs"
        " (VA - image_base).",
        f"# stats: functions={st['functions']} exports={st['exports']}"
        f" shimmed={st['shimmed']} skipped={st['skipped']}"
        f" named={st['named']}/{st['functions']}"
        f" ({st['named_pct']:.1f}%)",
        "",
    ]
    mod_pairs = [_kv("name", _toml_str(mod.name)), _kv("kind", _toml_str(mod.kind))]
    if mod.sha256:
        mod_pairs.append(_kv("sha256", _toml_str(mod.sha256)))
    else:
        mod_pairs.append(_kv("sha256", '""') + "  # unknown: set --sha256")
    mod_pairs.append(_kv("image_base", _hex(mod.image_base)))
    if mod.entry_rva:
        mod_pairs.append(_kv("entry_rva", _hex(mod.entry_rva)))
    else:
        mod_pairs.append(_kv("entry_rva", "0x0") + "  # unknown: set --entry-rva")
    if mod.image_size:
        mod_pairs.append(_kv("image_size", _hex(mod.image_size)))
    if mod.shim_targets:
        mod_pairs.append(_kv("shim_targets",
                             "[" + ", ".join(_toml_str(t)
                                             for t in mod.shim_targets) + "]"))
    if man.source:
        mod_pairs.append(_kv("source", _toml_str(man.source)))
    _row(lines, "[module]", mod_pairs)

    if not man.exports:
        lines.append("# No [[export]] rows.")
        lines.append("")
    for e in sorted(man.exports, key=lambda e: (e.rva, e.name)):
        pairs = [_kv("name", _toml_str(e.name)),
                 _kv("ordinal", str(e.ordinal)),
                 _kv("rva", _hex(e.rva)),
                 _kv("convention", _toml_str(e.convention)),
                 _kv("shim", "true" if e.shim else "false")]
        if e.shim and e.target:
            pairs.append(_kv("target", _toml_str(e.target)))
        if e.aliases:
            pairs.append(_kv("aliases",
                             "[" + ", ".join(_toml_str(a)
                                             for a in e.aliases) + "]"))
        if e.ghidra_name:
            pairs.append(_kv("ghidra_name", _toml_str(e.ghidra_name)))
        _row(lines, "[[export]]", pairs)

    for f in sorted(man.functions, key=lambda f: (f.entry, f.name)):
        pairs = [_kv("entry", _hex(f.entry)),
                 _kv("name", _toml_str(f.name)),
                 _kv("convention", _toml_str(f.convention))]
        if f.annotate:
            pairs.append(_kv("annotate", _toml_str(f.annotate)))
        if f.ghidra_name:
            pairs.append(_kv("ghidra_name", _toml_str(f.ghidra_name)))
        _row(lines, "[[function]]", pairs)

    if not man.known_globals:
        lines.append("# [[known_global]] — curated data addresses go here, e.g.")
        lines.append('# [[known_global]]\n# name = "sgptDataTables"')
        lines.append("# rva = 0x2d3a0\n# size = 0x28")
        lines.append('# comment = "master data-table pointer array"\n')
    for g in sorted(man.known_globals, key=lambda g: (g.rva, g.name)):
        pairs = [_kv("name", _toml_str(g.name)), _kv("rva", _hex(g.rva)),
                 _kv("size", _hex(g.size))]
        if g.comment:
            pairs.append(_kv("comment", _toml_str(g.comment)))
        _row(lines, "[[known_global]]", pairs)

    if not man.jumptables:
        lines.append("# [[jumptables]] — optional dispatch-site hints, e.g.")
        lines.append("# [[jumptables]]\n# site = 0x401234")
        lines.append("# targets = [0x401240, 0x401260]\n")
    for j in sorted(man.jumptables, key=lambda j: j.site):
        _row(lines, "[[jumptables]]",
             [_kv("site", _hex(j.site)),
              _kv("targets", "[" + ", ".join(_hex(t)
                                             for t in j.targets) + "]")])
    return "\n".join(lines) + "\n"


def save(man: Manifest, path: str) -> None:
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(dump(man))


# --------------------------------------------------------------------------
# stats / merge / validate
# --------------------------------------------------------------------------

def compute_stats(man: Manifest) -> dict:
    funcs = man.functions
    named = sum(1 for f in funcs if not is_default_name(f.name))
    shimmed = sum(1 for e in man.exports if e.shim)
    skipped = sum(1 for f in funcs if f.annotate == "skip")
    total = len(funcs)
    return {
        "functions": total,
        "exports": len(man.exports),
        "shimmed": shimmed,
        "skipped": skipped,
        "thunk_only": sum(1 for f in funcs if f.annotate == "thunk_only"),
        "named": named,
        "named_pct": (100.0 * named / total) if total else 0.0,
        "known_globals": len(man.known_globals),
        "jumptables": len(man.jumptables),
    }


def print_stats(man: Manifest, origin: str) -> None:
    st = compute_stats(man)
    print(f"{origin}: module={man.module.name} kind={man.module.kind}")
    print(f"  functions      : {st['functions']}"
          f" (skipped {st['skipped']}, thunk_only {st['thunk_only']})")
    print(f"  exports        : {st['exports']} (shimmed {st['shimmed']})")
    print(f"  named coverage : {st['named']}/{st['functions']}"
          f" = {st['named_pct']:.1f}%")
    print(f"  known_globals  : {st['known_globals']}"
          f"  jumptables: {st['jumptables']}")


def merge(man: Manifest, meta: dict, source: str = "") -> tuple[Manifest, list[str]]:
    """Diff-and-union a fresh Ghidra export into the manifest.

    Identity keys: functions by `entry`, exports by `rva`.
    Un-curated rows (Ghidra-default names) take the fresh name/convention;
    curated names keep theirs and record the fresh one as `ghidra_name`.
    `shim`, `target` and `annotate` are never touched. Entries only in the
    manifest are kept and reported.
    """
    notes: list[str] = []
    if source:
        man.source = source
    base = man.module.image_base
    fresh_f = _function_rows(meta, base)
    fresh_by_entry = {f.entry: f for f in fresh_f}
    kept = []
    for cur in man.functions:
        new = fresh_by_entry.pop(cur.entry, None)
        if new is None:
            notes.append(f"function {cur.name} @ {_hex(cur.entry)}: not in"
                         " fresh export — kept")
            kept.append(cur)
            continue
        if is_default_name(cur.name):
            if new.name != cur.name:
                notes.append(f"function @ {_hex(cur.entry)}: name"
                             f" {cur.name} -> {new.name}")
            cur.name, cur.convention = new.name, new.convention
            cur.ghidra_name = ""
        else:
            cur.ghidra_name = new.name if new.name != cur.name else ""
            if new.convention != cur.convention:
                notes.append(f"function {cur.name} @ {_hex(cur.entry)}:"
                             f" kept convention {cur.convention}"
                             f" (fresh analysis says {new.convention})")
        kept.append(cur)
    for entry, new in sorted(fresh_by_entry.items()):
        notes.append(f"function @ {_hex(entry)}: added ({new.name},"
                     f" {new.convention})")
        kept.append(new)
    man.functions = sorted(kept, key=lambda f: (f.entry, f.name))

    fresh_e = _export_rows(meta, base)
    fresh_by_rva = {e.rva: e for e in fresh_e}
    kept = []
    for cur in man.exports:
        new = fresh_by_rva.pop(cur.rva, None)
        if new is None:
            notes.append(f"export {cur.name} @ {_hex(cur.rva)}: not in fresh"
                         " export — kept")
            kept.append(cur)
            continue
        if is_default_name(cur.name):
            if new.name != cur.name:
                notes.append(f"export @ {_hex(cur.rva)}: name"
                             f" {cur.name} -> {new.name}")
            cur.name, cur.ordinal = new.name, new.ordinal
            cur.convention, cur.aliases = new.convention, new.aliases
            cur.ghidra_name = ""
        else:
            cur.ghidra_name = new.name if new.name != cur.name else ""
            cur.aliases = new.aliases
            if new.ordinal != cur.ordinal:
                notes.append(f"export {cur.name} @ {_hex(cur.rva)}: kept"
                             f" ordinal {cur.ordinal} (fresh says"
                             f" {new.ordinal})")
            if new.convention != cur.convention:
                notes.append(f"export {cur.name} @ {_hex(cur.rva)}: kept"
                             f" convention {cur.convention} (fresh says"
                             f" {new.convention})")
        kept.append(cur)
    for rva, new in sorted(fresh_by_rva.items()):
        notes.append(f"export @ {_hex(rva)}: added ({new.name})"
                     if new.name else f"export @ {_hex(rva)}: added")
        kept.append(new)
    man.exports = sorted(kept, key=lambda e: (e.rva, e.name))
    # known_globals / jumptables are purely curated — merge never touches them.
    return man, notes


def validate(man: Manifest) -> list[str]:
    """Return a list of error strings (empty == valid). Warnings go to notes
    with a 'warning:' prefix and do not fail validation."""
    errs: list[str] = []
    mod = man.module
    if not mod.name:
        errs.append("[module] name is empty")
    if mod.kind not in ("exe", "dll"):
        errs.append(f"[module] kind {mod.kind!r} not in (exe, dll)")
    if not mod.image_base:
        errs.append("[module] image_base is 0")
    if mod.sha256 and not re.fullmatch(r"[0-9a-f]{64}", mod.sha256):
        errs.append("[module] sha256 must be 64 lowercase hex chars")
    if mod.kind == "exe" and mod.entry_rva == 0:
        errs.append("warning: [module] entry_rva is 0 (unknown)")

    def check_rva(where: str, rva: int) -> None:
        if rva <= 0:
            errs.append(f"{where}: rva {_hex(rva)} not positive")
        if mod.image_size and rva >= mod.image_size:
            errs.append(f"{where}: rva {_hex(rva)} outside image"
                        f" (size {_hex(mod.image_size)})")

    seen_fn_entries: dict[int, str] = {}
    fn_entries = set()
    for f in man.functions:
        where = f"function {f.name!r} @ {_hex(f.entry)}"
        if f.entry in fn_entries:
            errs.append(f"{where}: duplicate entry")
        fn_entries.add(f.entry)
        check_rva(where, f.entry)
        if f.convention not in CONVENTIONS:
            errs.append(f"{where}: convention {f.convention!r} unknown")
        if f.annotate and f.annotate not in ANNOTATIONS:
            errs.append(f"{where}: annotate {f.annotate!r} not in"
                        f" {sorted(ANNOTATIONS)}")
        if not is_default_name(f.name) and f.name in seen_fn_entries.values():
            errs.append(f"{where}: duplicate curated name")
        seen_fn_entries[f.entry] = f.name

    seen_names: set[str] = set()
    seen_ordinals: dict[int, int] = {}
    for e in man.exports:
        where = f"export {e.name!r} @ {_hex(e.rva)}"
        check_rva(where, e.rva)
        if not e.name:
            errs.append(f"{where}: empty name")
        elif e.name in seen_names:
            errs.append(f"{where}: duplicate export name")
        seen_names.add(e.name)
        if e.ordinal in seen_ordinals:
            errs.append(f"{where}: ordinal {e.ordinal} already used by"
                        f" {seen_ordinals[e.ordinal]}")
        seen_ordinals[e.ordinal] = e.ordinal
        if e.convention not in CONVENTIONS:
            errs.append(f"{where}: convention {e.convention!r} unknown")
        if e.shim and not e.target:
            errs.append(f"{where}: shim=true needs a target")
        if e.target and e.target not in KNOWN_SHIM_TARGETS | set(mod.shim_targets):
            errs.append(f"{where}: shim target {e.target!r} unknown"
                        " (extend [module] shim_targets or pick from"
                        f" {sorted(KNOWN_SHIM_TARGETS)})")
        if e.rva not in fn_entries:
            errs.append(f"warning: {where}: no [[function]] at export rva")

    for g in man.known_globals:
        where = f"known_global {g.name!r} @ {_hex(g.rva)}"
        check_rva(where, g.rva)
        if g.size < 0:
            errs.append(f"{where}: negative size")
    fn_range = sorted(fn_entries)
    for j in man.jumptables:
        where = f"jumptable @ {_hex(j.site)}"
        check_rva(where, j.site)
        if not j.targets:
            errs.append(f"{where}: empty targets")
        for t in j.targets:
            check_rva(f"{where} target", t)
            if fn_range and t not in fn_entries:
                errs.append(f"warning: {where}: target {_hex(t)} is not a"
                            " known function entry")
    return errs


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="manifest tool for d2-recomp (init/stats/merge/validate)")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("init", help="bootstrap a manifest from a Ghidra JSON")
    p.add_argument("module_json")
    p.add_argument("-o", "--out", default=None,
                   help="output TOML (default metadata/<stem>.toml)")
    p.add_argument("--sha256", default="", help="sha256 of the binary")
    p.add_argument("--entry-rva", default=None,
                   help="entry point RVA (absent from the Ghidra JSON)")
    p = sub.add_parser("stats", help="print coverage counts")
    p.add_argument("manifest")
    p = sub.add_parser("merge",
                       help="union a fresh Ghidra JSON into the manifest")
    p.add_argument("manifest")
    p.add_argument("module_json")
    p = sub.add_parser("validate", help="schema + consistency checks")
    p.add_argument("manifest")
    args = ap.parse_args(argv)
    try:
        if args.cmd == "init":
            meta = load_json(args.module_json)
            man = manifest_from_json(
                meta, source=Path(args.module_json).name,
                sha256=args.sha256,
                entry_rva=int(args.entry_rva, 0) if args.entry_rva else None)
            out = args.out or f"metadata/{Path(meta['binary']).stem}.toml"
            save(man, out)
            print_stats(man, f"init -> {out}")
        elif args.cmd == "stats":
            print_stats(manifest_from_toml(args.manifest), args.manifest)
        elif args.cmd == "merge":
            man = manifest_from_toml(args.manifest)
            meta = load_json(args.module_json)
            man, notes = merge(man, meta, source=Path(args.module_json).name)
            save(man, args.manifest)
            print_stats(man, f"merge -> {args.manifest}")
            for n in notes:
                print(f"  {n}")
        elif args.cmd == "validate":
            man = manifest_from_toml(args.manifest)
            errs = validate(man)
            hard = [e for e in errs if not e.startswith("warning:")]
            for e in errs:
                print(f"  {e}")
            print(f"{args.manifest}: {'INVALID' if hard else 'OK'}"
                  f" ({len(hard)} errors, {len(errs) - len(hard)} warnings)")
            return 1 if hard else 0
    except (MetaError, OSError, json.JSONDecodeError, tomllib.TOMLDecodeError,
            KeyError, TypeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
