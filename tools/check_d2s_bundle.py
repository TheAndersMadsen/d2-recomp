#!/usr/bin/env python3
"""check_d2s_bundle.py — read-only hash validator for the five-table D2S bundle.

Validates that caller-provided table files match the exact size/SHA256 facts
recorded in metadata/assets/d2s_114b_tables.json (schema_version 1), plus the
bound target executable when explicitly requested. The tool never extracts,
writes, downloads, substitutes or repairs anything: it only reads the
manifest and the files the caller points at, and reports. On a mismatch it
fails with a distinct exit code; it never suggests or fetches replacement
bytes (e.g. from a 1.14d pack).

Inputs are explicit:
  --manifest PATH    manifest to validate against (default: the in-tree
                     metadata/assets/d2s_114b_tables.json)
  --table-dir DIR    directory containing the extracted tables, each named by
                     the final component of its manifest "member" path
                     (e.g. Armor.txt). Case-insensitive single matches are
                     accepted and reported; multiple case variants of the
                     same name are an AMBIGUOUS error, never a silent pick.
  --file NAME=PATH   explicit per-table mapping (NAME = manifest table name,
                     full member path, or member basename). Overrides
                     --table-dir for that table. No auto-discovery: tables
                     not covered by --file/--table-dir are MISSING.
  --target PATH      also validate the target executable (size + sha256)
                     against the manifest "target" block.
  --require-target   explicit mode: --target must be given and must match.
  --json             machine-readable summary on stdout (metadata only).

Item statuses: OK / MISSING (absent, not a regular file, unreadable) /
CHANGED (readable but size and/or sha256 differs) / AMBIGUOUS (mapping is
not unique). Exit codes: 0 all validated, 1 operational error (usage,
manifest unreadable or schema-invalid, --require-target without --target),
2 at least one MISSING, 3 at least one CHANGED, 4 at least one AMBIGUOUS.
With several classes present the codes take precedence AMBIGUOUS > MISSING
> CHANGED; every item is still reported individually.

No table bytes are ever printed — only names, paths, sizes and hashes.
Stdlib only.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path

TOOL_DIR = Path(__file__).resolve().parent
DEFAULT_MANIFEST = TOOL_DIR.parent / "metadata" / "assets" / "d2s_114b_tables.json"

SCHEMA_VERSION = 1
HASH_CHUNK = 1 << 20  # 1 MiB streaming reads; nothing is buffered whole

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_MISSING = 2
EXIT_CHANGED = 3
EXIT_AMBIGUOUS = 4

STATUS_OK = "OK"
STATUS_MISSING = "MISSING"
STATUS_CHANGED = "CHANGED"
STATUS_AMBIGUOUS = "AMBIGUOUS"


class UsageError(Exception):
    """Bad invocation or unusable manifest; reported with exit code 1."""


def is_sha256(text: object) -> bool:
    return (
        isinstance(text, str)
        and len(text) == 64
        and all(c in "0123456789abcdef" for c in text)
    )


def member_basename(member: str) -> str:
    """Final path component of a manifest member path ('data\\a\\X.txt')."""
    return member.replace("\\", "/").rstrip("/").rsplit("/", 1)[-1]


def load_manifest(path: Path) -> dict:
    """Read and schema-check the manifest; return the parsed object."""
    try:
        raw = path.read_bytes()
    except OSError as exc:
        raise UsageError(f"manifest unreadable: {path}: {exc}") from exc
    try:
        data = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, ValueError) as exc:
        raise UsageError(f"manifest is not valid JSON: {path}: {exc}") from exc
    if not isinstance(data, dict):
        raise UsageError(f"manifest top level must be an object: {path}")
    if data.get("schema_version") != SCHEMA_VERSION:
        raise UsageError(
            f"unsupported manifest schema_version {data.get('schema_version')!r}"
            f" (expected {SCHEMA_VERSION}): {path}"
        )
    tables = data.get("tables")
    if not isinstance(tables, list) or not tables:
        raise UsageError(f"manifest 'tables' must be a non-empty list: {path}")
    seen_names: set[str] = set()
    seen_members: set[str] = set()
    for index, entry in enumerate(tables):
        where = f"tables[{index}]"
        if not isinstance(entry, dict):
            raise UsageError(f"manifest {where} must be an object: {path}")
        for field in ("name", "member", "size", "sha256"):
            if field not in entry:
                raise UsageError(f"manifest {where} missing '{field}': {path}")
        if not isinstance(entry["name"], str) or not entry["name"]:
            raise UsageError(f"manifest {where} 'name' must be a non-empty string")
        if entry["name"] in seen_names:
            raise UsageError(f"manifest duplicate table name {entry['name']!r}: {path}")
        seen_names.add(entry["name"])
        if not isinstance(entry["member"], str) or not entry["member"]:
            raise UsageError(f"manifest {where} 'member' must be a non-empty string")
        if entry["member"] in seen_members:
            raise UsageError(f"manifest duplicate member {entry['member']!r}: {path}")
        seen_members.add(entry["member"])
        if not isinstance(entry["size"], int) or isinstance(entry["size"], bool) \
                or entry["size"] < 0:
            raise UsageError(f"manifest {where} 'size' must be a non-negative int")
        if not is_sha256(entry["sha256"]):
            raise UsageError(f"manifest {where} 'sha256' must be 64 lowercase hex chars")
    target = data.get("target")
    if target is not None:
        if not isinstance(target, dict):
            raise UsageError(f"manifest 'target' must be an object: {path}")
        for field in ("size", "sha256"):
            if field not in target:
                raise UsageError(f"manifest 'target' missing '{field}': {path}")
        if not isinstance(target["size"], int) or isinstance(target["size"], bool) \
                or target["size"] < 0:
            raise UsageError(f"manifest 'target' 'size' must be a non-negative int")
        if not is_sha256(target["sha256"]):
            raise UsageError(
                "manifest 'target' 'sha256' must be 64 lowercase hex chars"
            )
    return data


def hash_file(path: Path) -> tuple[int, str]:
    """Stream a file read-only; return (size, sha256hex). Never writes."""
    digest = hashlib.sha256()
    size = 0
    with open(path, "rb") as handle:
        while True:
            chunk = handle.read(HASH_CHUNK)
            if not chunk:
                break
            size += len(chunk)
            digest.update(chunk)
    return size, digest.hexdigest()


def resolve_by_table_dir(table_dir: Path, member: str) -> tuple[str, Path | None, list[str]]:
    """Resolve one table inside table_dir.

    Returns (status, resolved_path_or_None, case_variants):
    status is "resolved", "missing" or "ambiguous".
    """
    basename = member_basename(member)
    variants = sorted(
        entry.name
        for entry in os.scandir(table_dir)
        if entry.is_file(follow_symlinks=True) and entry.name.lower() == basename.lower()
    )
    if len(variants) == 1:
        return "resolved", table_dir / variants[0], variants
    if len(variants) > 1:
        return "ambiguous", None, variants
    return "missing", None, []


def match_explicit_key(key: str, tables: list[dict]) -> dict:
    """Match a --file NAME=PATH key to exactly one manifest table entry."""
    hits = [
        entry
        for entry in tables
        if key == entry["name"]
        or key == entry["member"]
        or key == member_basename(entry["member"])
    ]
    if len(hits) == 1:
        return hits[0]
    raise UsageError(
        f"--file key {key!r} matches "
        + ("no manifest table" if not hits else f"{len(hits)} manifest tables")
    )


def validate(manifest_path: Path, table_dir: Path | None,
             explicit: dict[str, Path], target_path: Path | None) -> dict:
    """Validate every manifest table and (if given) the target.

    Pure read-only: opens files only in binary-read mode; writes nothing.
    """
    manifest = load_manifest(manifest_path)
    tables = manifest["tables"]
    results: list[dict] = []
    mapped: set[str] = set()

    for key, path in explicit.items():
        entry = match_explicit_key(key, tables)
        mapped.add(entry["name"])
        results.append(check_table(entry, path, "explicit"))

    if table_dir is not None:
        if not table_dir.is_dir():
            raise UsageError(f"--table-dir is not a directory: {table_dir}")
        for entry in tables:
            if entry["name"] in mapped:
                continue
            status, resolved, variants = resolve_by_table_dir(table_dir, entry["member"])
            if status == "resolved":
                results.append(check_table(entry, resolved, "table-dir"))
            elif status == "ambiguous":
                results.append({
                    "name": entry["name"],
                    "member": entry["member"],
                    "source": "table-dir",
                    "path": None,
                    "status": STATUS_AMBIGUOUS,
                    "reason": "multiple case variants: " + ", ".join(variants),
                    "expected_size": entry["size"],
                    "actual_size": None,
                    "expected_sha256": entry["sha256"],
                    "actual_sha256": None,
                })
            else:
                results.append({
                    "name": entry["name"],
                    "member": entry["member"],
                    "source": "table-dir",
                    "path": None,
                    "status": STATUS_MISSING,
                    "reason": "absent",
                    "expected_size": entry["size"],
                    "actual_size": None,
                    "expected_sha256": entry["sha256"],
                    "actual_sha256": None,
                })

    for entry in tables:
        if entry["name"] not in mapped and table_dir is None:
            results.append({
                "name": entry["name"],
                "member": entry["member"],
                "source": None,
                "path": None,
                "status": STATUS_MISSING,
                "reason": "no --file/--table-dir covers this table",
                "expected_size": entry["size"],
                "actual_size": None,
                "expected_sha256": entry["sha256"],
                "actual_sha256": None,
            })

    results.sort(key=lambda item: item["name"])

    target_result = None
    if target_path is not None:
        block = manifest.get("target")
        if block is None:
            raise UsageError(
                f"--target given but manifest has no 'target' block: {manifest_path}"
            )
        target_result = check_target(block, target_path)

    counts = {STATUS_OK: 0, STATUS_MISSING: 0, STATUS_CHANGED: 0, STATUS_AMBIGUOUS: 0}
    for item in results:
        counts[item["status"]] += 1
    if target_result is not None:
        counts[target_result["status"]] += 1
    if counts[STATUS_AMBIGUOUS]:
        result, code = "fail", EXIT_AMBIGUOUS
    elif counts[STATUS_MISSING]:
        result, code = "fail", EXIT_MISSING
    elif counts[STATUS_CHANGED]:
        result, code = "fail", EXIT_CHANGED
    else:
        result, code = "pass", EXIT_OK
    return {
        "manifest": str(manifest_path),
        "schema_version": manifest.get("schema_version"),
        "manifest_status": manifest.get("status"),
        "tables": results,
        "target": target_result,
        "counts": counts,
        "result": result,
        "exit_code": code,
    }


def check_table(entry: dict, path: Path, source: str) -> dict:
    """Hash one resolved table file read-only and classify the outcome."""
    item = {
        "name": entry["name"],
        "member": entry["member"],
        "source": source,
        "path": str(path),
        "expected_size": entry["size"],
        "expected_sha256": entry["sha256"],
        "actual_size": None,
        "actual_sha256": None,
        "reason": None,
    }
    try:
        if not path.is_file():
            item["status"] = STATUS_MISSING
            item["reason"] = "not-a-regular-file"
            return item
        actual_size, actual_hash = hash_file(path)
    except OSError as exc:
        item["status"] = STATUS_MISSING
        item["reason"] = f"unreadable: {exc}"
        return item
    item["actual_size"] = actual_size
    item["actual_sha256"] = actual_hash
    reasons = []
    if actual_size != entry["size"]:
        reasons.append("size")
    if actual_hash != entry["sha256"]:
        reasons.append("sha256")
    if reasons:
        item["status"] = STATUS_CHANGED
        item["reason"] = "changed:" + "+".join(reasons)
    else:
        item["status"] = STATUS_OK
    return item


def check_target(block: dict, path: Path) -> dict:
    """Validate the target executable against the manifest target block."""
    item = {
        "path": str(path),
        "expected_size": block["size"],
        "expected_sha256": block["sha256"],
        "actual_size": None,
        "actual_sha256": None,
        "reason": None,
    }
    try:
        if not path.is_file():
            item["status"] = STATUS_MISSING
            item["reason"] = "not-a-regular-file"
            return item
        actual_size, actual_hash = hash_file(path)
    except OSError as exc:
        item["status"] = STATUS_MISSING
        item["reason"] = f"unreadable: {exc}"
        return item
    item["actual_size"] = actual_size
    item["actual_sha256"] = actual_hash
    reasons = []
    if actual_size != block["size"]:
        reasons.append("size")
    if actual_hash != block["sha256"]:
        reasons.append("sha256")
    if reasons:
        item["status"] = STATUS_CHANGED
        item["reason"] = "changed:" + "+".join(reasons)
    else:
        item["status"] = STATUS_OK
    return item


def render_text(report: dict) -> str:
    lines = [
        f"manifest  {report['manifest']}  schema={report['schema_version']}"
        f" status={report['manifest_status']}"
    ]
    for item in report["tables"]:
        if item["status"] == STATUS_OK:
            lines.append(
                f"table    {item['name']:<14} {item['path']}"
                f"  size {item['actual_size']}/{item['expected_size']}  sha256 ok"
            )
        else:
            lines.append(
                f"table    {item['name']:<14} {item['status']}"
                f" ({item['reason']})  member={item['member']}"
                f" expected size={item['expected_size']}"
                f" sha256={item['expected_sha256']}"
                + (f"  actual size={item['actual_size']}" if item["actual_size"] is not None else "")
                + (f" sha256={item['actual_sha256']}" if item["actual_sha256"] else "")
            )
    target = report["target"]
    if target is not None:
        if target["status"] == STATUS_OK:
            lines.append(
                f"target   {target['path']}  size"
                f" {target['actual_size']}/{target['expected_size']}  sha256 ok"
            )
        else:
            lines.append(
                f"target   {target['path']}  {target['status']} ({target['reason']})"
                f" expected size={target['expected_size']}"
                f" sha256={target['expected_sha256']}"
                + (f"  actual size={target['actual_size']}" if target["actual_size"] is not None else "")
                + (f" sha256={target['actual_sha256']}" if target["actual_sha256"] else "")
            )
    counts = report["counts"]
    lines.append(
        f"RESULT: {report['result']}  ok={counts[STATUS_OK]}"
        f" missing={counts[STATUS_MISSING]} changed={counts[STATUS_CHANGED]}"
        f" ambiguous={counts[STATUS_AMBIGUOUS]}"
    )
    return "\n".join(lines)


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Read-only validator for the d2s_114b_tables hash bundle."
    )
    parser.add_argument(
        "--manifest", type=Path, default=DEFAULT_MANIFEST,
        help="bundle manifest (default: metadata/assets/d2s_114b_tables.json)",
    )
    parser.add_argument(
        "--table-dir", type=Path, default=None,
        help="directory of extracted tables named by member basename",
    )
    parser.add_argument(
        "--file", action="append", default=[], metavar="NAME=PATH",
        help="explicit table mapping; repeatable; overrides --table-dir",
    )
    parser.add_argument(
        "--target", type=Path, default=None,
        help="also validate this target executable against the manifest",
    )
    parser.add_argument(
        "--require-target", action="store_true",
        help="require --target (explicit mode); fail with exit 1 otherwise",
    )
    parser.add_argument("--json", action="store_true", help="JSON summary output")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    explicit: dict[str, Path] = {}
    try:
        for spec in args.file:
            key, sep, value = spec.partition("=")
            if not sep or not key or not value:
                raise UsageError(f"--file expects NAME=PATH, got {spec!r}")
            if key in explicit:
                raise UsageError(f"--file key given twice: {key!r}")
            explicit[key] = Path(value)
        if args.require_target and args.target is None:
            raise UsageError("--require-target needs --target PATH")
        report = validate(
            args.manifest, args.table_dir, explicit, args.target
        )
    except UsageError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return EXIT_ERROR
    if args.json:
        print(json.dumps(report, indent=2, sort_keys=True))
    else:
        print(render_text(report))
    return report["exit_code"]


if __name__ == "__main__":
    raise SystemExit(main())
