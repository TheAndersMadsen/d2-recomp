#!/usr/bin/env python3
"""Validate x86 import ABI facts and audit PE imports; stdlib only.

An ABI match does not establish that a native shim is implemented. Output
artifacts are restricted to the repository's ignored build/ and priv/ trees.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import sys
from collections import Counter
from pathlib import Path
from typing import Any

if __package__:
    from .pe import IMAGE_FILE_MACHINE_I386, PEError, PEImage
else:
    from pe import IMAGE_FILE_MACHINE_I386, PEError, PEImage

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_CATALOGUE = ROOT / "metadata/win32-import-contracts.json"
KINDS = {"integer", "handle", "guest_pointer", "guest_code_pointer",
         "guest_pointer_or_integer", "value_struct", "unknown", "void"}
STATUSES = {"verified", "partial", "unverified"}


class ContractError(ValueError):
    """Invalid or ambiguous contract data; never silently pick a signature."""


def normalize_dll(dll: str) -> str:
    """Case-fold an ASCII DLL basename; do not infer paths or extensions."""
    if not isinstance(dll, str) or not re.fullmatch(r"[A-Za-z0-9_.-]+\.dll", dll,
                                                   flags=re.IGNORECASE | re.ASCII):
        raise ContractError(f"invalid DLL basename: {dll!r}")
    return dll.lower()


def import_key(dll: str, symbol: str | int) -> tuple[str, str, str | int]:
    dll = normalize_dll(dll)
    if type(symbol) is int and 0 <= symbol <= 65535:
        return dll, "ordinal", symbol
    if isinstance(symbol, str) and symbol and all(32 <= ord(c) < 127 for c in symbol):
        return dll, "symbol", symbol
    raise ContractError(f"invalid exact import identifier: {symbol!r}")


def _integer(value: Any, minimum: int = 0) -> bool:
    return type(value) is int and value >= minimum


def _require(condition: bool, label: str, reason: str) -> None:
    if not condition:
        raise ContractError(f"{label}: {reason}")


def _value(value: Any, label: str, *, result: bool) -> None:
    _require(isinstance(value, dict), label, "expected a type record")
    _require(isinstance(value.get("type"), str) and bool(value["type"]),
             label, "missing SDK type")
    kind = value.get("kind")
    _require(isinstance(kind, str) and kind in KINDS, label, "invalid value kind")
    if result:
        bits = value.get("bits")
        _require(_integer(bits) and bits in (0, 8, 16, 32, 64), label,
                 "invalid x86 return width")
        _require((kind == "void") == (bits == 0), label, "void/width mismatch")
        if kind in {"handle", "guest_pointer", "guest_code_pointer",
                    "guest_pointer_or_integer"}:
            _require(bits == 32, label, "x86 pointers/handles require 32 bits")
    else:
        _require(kind != "void", label, "void is not a parameter")
        size = value.get("stack_bytes")
        _require(_integer(size, 4) and size % 4 == 0, label,
                 "parameter stack width must be a positive multiple of 4")
        if kind in {"handle", "guest_pointer", "guest_code_pointer",
                    "guest_pointer_or_integer"}:
            _require(size == 4, label, "x86 pointers/handles require one stack slot")
        _require(isinstance(value.get("name"), str) and bool(value["name"]),
                 label, "missing parameter name")


class Catalogue:
    def __init__(self, data: dict[str, Any]):
        _require(isinstance(data, dict), "catalogue", "expected an object")
        _require(type(data.get("schema_version")) is int and data["schema_version"] == 1,
                 "catalogue", "unsupported schema_version")
        _require(data.get("architecture") == "x86" and
                 type(data.get("pointer_bits")) is int and data["pointer_bits"] == 32,
                 "catalogue", "only x86/32-bit guest pointers are supported")
        sources = data.get("sources")
        _require(isinstance(sources, dict), "catalogue", "missing evidence sources")
        for name, source in sources.items():
            _require(isinstance(source, dict) and isinstance(source.get("url"), str)
                     and source["url"].startswith("https://"), str(name),
                     "evidence source needs an HTTPS URL")
        rows = data.get("contracts")
        _require(isinstance(rows, list), "catalogue", "contracts must be an array")
        self.data = data
        self.index: dict[tuple[str, str, str | int], dict[str, Any]] = {}
        for number, row in enumerate(rows):
            label = f"contract[{number}]"
            _require(isinstance(row, dict), label, "expected an object")
            _require(("symbol" in row) != ("ordinal" in row), label,
                     "exactly one of symbol or ordinal is required")
            identifier = row.get("symbol", row.get("ordinal"))
            key = import_key(row.get("dll"), identifier)
            label = f"{key[0]}!{identifier}"
            _require(("symbol" in row) == (key[1] == "symbol"), label,
                     "symbol must be a string and ordinal must be an integer")
            _require(row["dll"] == key[0], label, "stored DLL must be normalized")
            if key in self.index:
                reason = "duplicate contract" if self.index[key] == row else "conflicting contracts"
                raise ContractError(f"{label}: {reason}")
            self._validate_row(row, label, sources)
            self.index[key] = row

    @staticmethod
    def _validate_row(row: dict[str, Any], label: str, sources: dict[str, Any]) -> None:
        status = row.get("status")
        _require(isinstance(status, str) and status in STATUSES, label, "invalid status")
        convention = row.get("calling_convention")
        _require(convention in ("stdcall", "cdecl", "unknown"), label,
                 "invalid calling convention")
        for field in ("argument_count", "parameters", "return", "stack_bytes", "evidence", "notes"):
            _require(field in row, label, f"missing {field}")
        count = row["argument_count"]
        _require(count is None or count == "variable" or _integer(count), label,
                 "argument_count must be an integer, variable, or null")
        size = row["stack_bytes"]
        _require(size is None or (_integer(size) and size % 4 == 0), label,
                 "invalid stack_bytes")
        params = row["parameters"]
        _require(params is None or isinstance(params, list), label, "invalid parameters")
        if params is not None:
            for i, param in enumerate(params):
                _value(param, f"{label} parameter[{i}]", result=False)
            if _integer(count):
                _require(len(params) == count, label, "argument_count/parameters mismatch")
                _require(size == sum(p["stack_bytes"] for p in params), label,
                         "stack_bytes/parameter widths mismatch")
            elif count == "variable":
                _require(_integer(row.get("fixed_argument_count")) and
                         row["fixed_argument_count"] == len(params), label,
                         "variadic fixed_argument_count/parameters mismatch")
            else:
                raise ContractError(f"{label}: known parameters need a known argument count")
        if count == "variable":
            _require(convention == "cdecl" and size is None, label,
                     "variadic imports require cdecl and unknown total stack_bytes")
        else:
            _require("fixed_argument_count" not in row, label,
                     "fixed_argument_count is reserved for variadic imports")
        if row["return"] is not None:
            _value(row["return"], label + " return", result=True)
        evidence = row["evidence"]
        _require(isinstance(evidence, list), label, "evidence must be an array")
        facts: set[str] = set()
        for item in evidence:
            _require(isinstance(item, dict) and isinstance(item.get("source"), str)
                     and item["source"] in sources, label, "unknown evidence source")
            _require(isinstance(item.get("locator"), str) and bool(item["locator"]),
                     label, "evidence needs a locator")
            _require(isinstance(item.get("facts"), list) and
                     all(isinstance(fact, str) for fact in item["facts"]),
                     label, "evidence facts must be strings")
            facts.update(item["facts"])
        _require(isinstance(row["notes"], list) and
                 all(isinstance(note, str) for note in row["notes"]),
                 label, "notes must be strings")
        if convention != "unknown":
            _require("calling_convention" in facts, label,
                     "known convention needs authoritative evidence")
        if params is None and size is not None:
            _require("stack_bytes" in facts, label,
                     "stack byte count without parameters needs explicit evidence")
        if status == "verified":
            _require(convention != "unknown" and count is not None and
                     params is not None and row["return"] is not None, label,
                     "verified contract is incomplete")
            _require(not any(p["kind"] == "unknown" for p in params) and
                     row["return"]["kind"] != "unknown", label,
                     "verified contract has unknown types")
            _require({"calling_convention", "argument_count", "parameters", "return"} <= facts,
                     label, "verified signature lacks evidence")

    def lookup(self, dll: str, symbol: str | int) -> dict[str, Any] | None:
        return self.index.get(import_key(dll, symbol))


def _unique_json(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result = {}
    for key, value in pairs:
        if key in result:
            raise ContractError(f"duplicate JSON field: {key}")
        result[key] = value
    return result


def load_catalogue(path: str | Path = DEFAULT_CATALOGUE) -> Catalogue:
    with open(path, encoding="utf-8") as stream:
        return Catalogue(json.load(stream, object_pairs_hook=_unique_json))


def callee_pop_bytes(contract: dict[str, Any] | None) -> int | None:
    """Argument cleanup only: excludes the four-byte return-address slot.

    Partial decorated vendor imports can have verified cleanup but unknown
    return/parameter types. Such knowledge never authorizes a shim binding.
    """
    if contract is None:
        return None
    convention = contract["calling_convention"]
    if convention == "cdecl":
        return 0
    if convention == "stdcall":
        return contract["stack_bytes"]
    return None


def image_imports(image: PEImage) -> list[tuple[str, str | int, str]]:
    """Static plus delay imports (PE directory 13, not COM directory 14)."""
    if image.machine != IMAGE_FILE_MACHINE_I386:
        raise PEError("import contracts require PE32/i386")
    result = [(mod.dll, symbol, "static")
              for mod in image.imports() for symbol in mod.thunks]
    directory = image.directory(13)
    if directory is None:
        return result
    rva, size = directory
    terminated = False
    for offset in range(0, size - 31, 32):
        descriptor = struct.unpack("<8I", image.read(rva + offset, 32))
        if not any(descriptor):
            terminated = True
            break
        attrs, name, _hmod, _iat, lookup, _bound, _unload, _time = descriptor
        if attrs not in (0, 1) or not name or not lookup:
            raise PEError("invalid delay-import descriptor or missing name table")
        convert = (lambda address: address) if attrs == 1 else (lambda address: address - image.image_base)
        dll = image._cstr(convert(name))
        thunk = convert(lookup)
        # Reading each entry is checked by pe.py; also bound the walk by EOF size.
        for _ in range(len(image.data) // 4 + 1):
            value = image._u32_at_rva(thunk)
            if not value:
                break
            symbol = (value & 0xFFFF) if value & 0x80000000 else image._cstr(convert(value) + 2)
            result.append((dll, symbol, "delay"))
            thunk += 4
        else:
            raise PEError("unterminated delay-import name table")
    if not terminated:
        raise PEError("unterminated delay-import descriptor table")
    return result


def audit_imports(imports: list[tuple[str, str | int, str]], catalogue: Catalogue) -> dict[str, Any]:
    rows = []
    by_dll: dict[str, Counter] = {}
    for dll, symbol, table in imports:
        contract = catalogue.lookup(dll, symbol)
        normalized = normalize_dll(dll)
        status = contract["status"] if contract else "unknown"
        cleanup = callee_pop_bytes(contract)
        rows.append({"dll": normalized,
                     **({"symbol": symbol} if isinstance(symbol, str) else {"ordinal": symbol}),
                     "table": table, "status": status,
                     "calling_convention": contract["calling_convention"] if contract else "unknown",
                     "argument_count": contract["argument_count"] if contract else None,
                     "stack_bytes": contract["stack_bytes"] if contract else None,
                     "callee_pop_bytes": cleanup,
                     "abi_verified": status == "verified",
                     "shim_implemented": None,
                     "contract": contract})
        counts = by_dll.setdefault(normalized, Counter())
        counts["total"] += 1
        counts[status] += 1
        counts["cleanup_known"] += cleanup is not None
    totals = Counter({"total": len(rows), "cleanup_known": sum(r["callee_pop_bytes"] is not None for r in rows)})
    totals.update(r["status"] for r in rows)
    keys = ("total", "verified", "partial", "unverified", "unknown", "cleanup_known")
    return {"schema_version": 1, "architecture": "x86",
            "summary": {k: totals[k] for k in keys},
            "by_dll": {dll: {k: counts[k] for k in keys} for dll, counts in sorted(by_dll.items())},
            "imports": sorted(rows, key=lambda r: (r["dll"], r["table"],
                       0 if "symbol" in r else 1, r.get("symbol", ""), r.get("ordinal", 0)))}


def _artifact_path(path: str, *, build_only: bool = False) -> Path:
    candidate = Path(path).resolve()
    folders = ("build",) if build_only else ("build", "priv")
    _require(any(candidate.is_relative_to(ROOT / folder) for folder in folders),
             str(candidate), "registration plans must remain under ignored build/" if build_only
             else "generated outputs must remain under ignored build/ or priv/")
    return candidate


def write_json(path: str, value: Any, *, build_only: bool = False) -> None:
    destination = _artifact_path(path, build_only=build_only)
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def registration_plan(report: dict[str, Any]) -> dict[str, Any]:
    bindings = []
    fields = ("dll", "table", "status", "calling_convention", "argument_count",
              "callee_pop_bytes", "abi_verified")
    for row in report["imports"]:
        binding = {key: row[key] for key in fields}
        identifier = "symbol" if "symbol" in row else "ordinal"
        binding[identifier] = row[identifier]
        binding.update(target=None, implemented=False)
        bindings.append(binding)
    return {"schema_version": 1,
            "notice": "ABI review skeleton only. No shim is registered or implemented by this plan.",
            "bindings": bindings}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    validate = sub.add_parser("validate", help="validate contract schema, identities, and evidence")
    validate.add_argument("--catalogue", type=Path, default=DEFAULT_CATALOGUE)
    audit = sub.add_parser("audit", help="audit static and delay PE32/i386 imports")
    audit.add_argument("image", type=Path)
    audit.add_argument("--catalogue", type=Path, default=DEFAULT_CATALOGUE)
    audit.add_argument("--json", action="store_true", help="emit deterministic JSON to stdout")
    audit.add_argument("--output", help="write JSON under build/ or priv/")
    audit.add_argument("--registration-plan", help="write an unimplemented binding skeleton under build/")
    audit.add_argument("--strict", action="store_true", help="exit 1 unless every import ABI is verified")
    args = parser.parse_args(argv)
    try:
        catalogue = load_catalogue(args.catalogue)
        if args.command == "validate":
            counts = Counter(c["status"] for c in catalogue.index.values())
            print(f"import_contracts: valid — {len(catalogue.index)} contracts; "
                  f"{counts['verified']} verified, {counts['partial']} partial, {counts['unverified']} unverified")
            return 0
        # Check destinations before reading a large image or writing any output.
        if args.output:
            _artifact_path(args.output)
        if args.registration_plan:
            _artifact_path(args.registration_plan, build_only=True)
        image = PEImage.from_file(str(args.image))
        report = audit_imports(image_imports(image), catalogue)
        report["image"] = {"path": str(args.image), "sha256": hashlib.sha256(image.data).hexdigest()}
        report["delay_imports_included"] = True
        if args.output:
            write_json(args.output, report)
        if args.registration_plan:
            write_json(args.registration_plan, registration_plan(report), build_only=True)
        if args.json:
            print(json.dumps(report, indent=2, sort_keys=True))
        else:
            for dll, count in report["by_dll"].items():
                print(f"{dll}: {count['verified']}/{count['total']} verified; "
                      f"{count['partial']} partial, {count['unverified']} unverified, {count['unknown']} unknown; "
                      f"cleanup known {count['cleanup_known']}/{count['total']}")
            summary = report["summary"]
            print(f"TOTAL: {summary['total']} imports; {summary['verified']} verified, "
                  f"{summary['partial']} partial, {summary['unverified']} unverified, {summary['unknown']} unknown; "
                  f"cleanup known {summary['cleanup_known']}/{summary['total']}")
            for row in report["imports"]:
                if not row["abi_verified"]:
                    name = row.get("symbol", f"ordinal {row.get('ordinal')}")
                    print(f"  {row['status']}: {row['dll']}!{name}")
            print("ABI coverage only; shim implementation and marshaling are not assessed.")
        return int(args.strict and report["summary"]["verified"] != report["summary"]["total"])
    except (OSError, ContractError, PEError, struct.error, json.JSONDecodeError) as exc:
        print(f"import_contracts: error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
