#!/usr/bin/env python3
"""make_recovery_manifest.py — author a hash-pinned supplement manifest.

    python3 tools/recomp/make_recovery_manifest.py \
        --pcode build/MY-FREEZE/base.jsonl --meta build/MY-FREEZE/meta.json \
        --image build/MY-FREEZE/Game.exe \
        --recovery build/game/recovery/w19-input-state-0 [...] \
        --out build/w24-overlay-manifest/run-X/supplements.json

Produces the schema-version-1 document consumed by
`build_game.py --supplement-manifest` (docs/reversing/BUILD_GAME.md). Design
contract:

  * Explicit inputs only. Base P-code, metadata, image and every recovery
    directory are named on the command line. Nothing scans `build/game/recovery`
    or any other tree; an unlisted sibling recovery group is never included.
    Listing a directory is the operator's acceptance declaration — this tool
    records identity, it never infers or grants acceptance.
  * Base gaps are preserved by default: the canonical decode-only gap export
    (`--gaps`, default build/ghidra/game114b_gaps.jsonl when present) becomes
    the first hash-pinned row, because manifest mode replaces the legacy
    default supplement list. `--no-gaps` omits it explicitly.
  * Every supplement is validated by exact identity: lowercase SHA256 of the
    decoded file and of its recovery-evidence file, the exact function-entry
    inventory parsed with the same rules the consumer applies, unique entries
    per file, no two distinct files sharing an entry, and PE image identity
    (sha256/image_base/machine) read from the image itself.
  * Identical decoded bytes are deduplicated deterministically in first-seen
    order; the decision is recorded in the generation report.
  * Read-only on inputs, with a drift stop: every input is hashed before and
    re-hashed after validation; any change aborts with no output written.
    The report freezes the accepted reports' hashes for later comparison.
  * Output goes only beneath this worktree's ignored build/ (FLEET rule 3).
    The manifest contains no timestamps, so the same inputs and arguments
    produce byte-identical output.

Stdlib only. Validation here is identity/provenance checking; it is not a
semantic verifier and evidence hashes are not proof of correctness.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

from pe import PEImage                                        # noqa: E402

SCHEMA_VERSION = 1
CANON_GAPS = ROOT / "build/ghidra/game114b_gaps.jsonl"


class ManifestError(Exception):
    """Any fail-closed authoring/validation problem."""


def file_sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def unique_object(pairs):
    """Reject duplicate JSON keys exactly like the manifest consumer."""
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ManifestError(f"duplicate JSON key: {key}")
        obj[key] = value
    return obj


def function_entries(text: str, source: Path) -> list[int]:
    """Exact function-entry inventory of a supplement export.

    Mirrors build_game.load_manifest_inputs: one whole-document JSON export
    (a function with "ops", or a document with a "functions" list) or JSONL
    with "//" comment lines. Inventory mismatches are what the consumer
    rejects at build time; failing here keeps authored manifests buildable.
    """
    try:
        docs = [json.loads(text, object_pairs_hook=unique_object)]
    except json.JSONDecodeError:
        try:
            docs = [json.loads(line, object_pairs_hook=unique_object)
                    for line in text.splitlines()
                    if line.strip() and not line.lstrip().startswith("//")]
        except json.JSONDecodeError as exc:
            raise ManifestError(f"{source}: unparseable JSON/JSONL: {exc}") from exc
    except ManifestError as exc:
        raise ManifestError(f"{source}: {exc}") from exc
    functions = [f for d in docs
                 for f in ([d] if "ops" in d else d.get("functions", []))]
    entries = []
    for function in functions:
        entry = function.get("entry") if isinstance(function, dict) else None
        if type(entry) is not int or not 0 <= entry <= 0xFFFFFFFF:
            raise ManifestError(f"{source}: invalid function entry {entry!r}")
        entries.append(entry)
    if len(set(entries)) != len(entries):
        raise ManifestError(f"{source}: repeated function entries in one export")
    return entries


class Input:
    """One frozen input file (hashed before use and re-hashed before write)."""

    def __init__(self, role: str, path: Path):
        self.role = role
        self.arg = str(path)
        self.path = path.absolute()
        if not self.path.is_file():
            raise ManifestError(f"required input missing or not a regular "
                                f"file: {path}")
        self.resolved = self.path.resolve()
        self.sha256 = file_sha256(self.path)
        self.size = self.path.stat().st_size

    def record(self) -> dict:
        return {"role": self.role, "path": self.arg,
                "resolved_path": str(self.resolved),
                "sha256": self.sha256, "bytes": self.size}

    def reverify(self) -> str | None:
        current = file_sha256(self.path)
        return None if current == self.sha256 else current


def build_input_set(args) -> tuple[list[Input], list[dict]]:
    """Freeze every input and return (inputs, recovery group specs)."""
    recovery = []
    for raw in args.recovery:
        directory = Path(raw)
        if not directory.is_dir():
            raise ManifestError(f"--recovery must be an existing directory, "
                                f"not {raw}")
        decoded = directory / "decoded.jsonl"
        if not decoded.is_file():
            raise ManifestError(f"{directory}: missing decoded.jsonl; a "
                                f"recovery group is identified by its decoded "
                                f"export, not by directory listing")
        evidence = args.evidence_map.get(str(directory.resolve()))
        if evidence is None:
            evidence = directory / "recovery.json"
        else:
            evidence = Path(evidence)
        if not evidence.is_file():
            raise ManifestError(f"{directory}: recovery evidence file missing: "
                                f"{evidence}")
        description = args.description_map.get(str(directory.resolve()))
        if description is None:
            description = (f"Recovery group '{directory.name}': decoded "
                           f"supplement explicitly supplied as accepted by the "
                           f"operator on the command line; identity pinned to "
                           f"evidence file {evidence.name} (hash-pinned "
                           f"provenance, not a semantic verifier).")
        recovery.append({"directory": directory.resolve(), "decoded": decoded,
                         "evidence": evidence, "description": description})

    inputs = [Input("pcode", args.pcode), Input("meta", args.meta),
              Input("image", args.image)]
    if args.gaps is not None:
        inputs.append(Input("gaps", args.gaps))
        if args.gaps_evidence is not None:
            inputs.append(Input("gaps_evidence", args.gaps_evidence))
    for group in recovery:
        inputs.append(Input("supplement", group["decoded"]))
        inputs.append(Input("evidence", group["evidence"]))
    return inputs, recovery


def image_identity(path: Path) -> dict:
    """Read PE identity straight from the image, as the consumer will."""
    try:
        pe = PEImage.from_file(str(path))
    except Exception as exc:                                  # noqa: BLE001
        raise ManifestError(f"{path}: not a parseable PE image: {exc}") from exc
    return {"sha256": file_sha256(path), "image_base": int(pe.image_base),
            "machine": int(pe.machine)}


def build_rows(args, recovery: list[dict]) -> tuple[list[dict], list[dict]]:
    """Validated, deterministically deduplicated manifest rows."""
    rows: list[dict] = []
    seen: dict[str, dict] = {}
    dropped: list[dict] = []
    owners: dict[int, dict] = {}

    def add_row(source: Path, entries: list[int], description: str,
                evidence: Path, evidence_sha: str, label: str) -> None:
        sha = file_sha256(source)
        previous = seen.get(sha)
        if previous is not None:
            dropped.append({"label": label, "path": str(source),
                            "sha256": sha, "duplicate_of": previous["label"]})
            return
        for entry in entries:
            clash = owners.get(entry)
            if clash is not None:
                raise ManifestError(
                    f"{label}: function entry {entry:#x} is also supplied by "
                    f"{clash}; distinct files sharing an entry are rejected "
                    f"by the lifter merge contract")
        row = {"path": Path(os.path.relpath(source, args.out.parent)).as_posix(),
               "sha256": sha, "entries": list(entries),
               "provenance": {
                   "description": description,
                   "path": Path(os.path.relpath(evidence, args.out.parent)
                                ).as_posix(),
                   "sha256": evidence_sha}}
        if not row["provenance"]["description"].strip():
            raise ManifestError(f"{label}: provenance description is required")
        seen[sha] = {"label": label, "row": row}
        owners.update({entry: label for entry in entries})
        rows.append(row)

    if args.gaps is not None:
        gaps_sha = file_sha256(args.gaps)
        entries = function_entries(args.gaps.read_text(encoding="utf-8"),
                                   args.gaps)
        evidence = (args.gaps_evidence if args.gaps_evidence is not None
                    else args.gaps)
        add_row(args.gaps, entries,
                "Canonical decode-only gap supplement preserved as the first "
                "row so manifest mode keeps the legacy default input; "
                "hash-pinned identity only, no separate acceptance report.",
                evidence, file_sha256(evidence), "gaps")
    for group in recovery:
        decoded = group["decoded"]
        entries = function_entries(decoded.read_text(encoding="utf-8"), decoded)
        add_row(decoded, entries, group["description"], group["evidence"],
                file_sha256(group["evidence"]), decoded.parent.name)
    return rows, dropped


def check_base_pcode(args, rows: list[dict]) -> dict:
    """Optional exact overlap check against the real base P-code export.

    Parses every export line and rejects any row entry the base export
    already owns — the same rule merge_supplement enforces at build time,
    applied early. Off by default because the canonical export is ~800 MB.
    """
    base: set[int] = set()
    parsed = 0
    with args.pcode.open("r", encoding="utf-8") as stream:
        for line in stream:
            if not line.strip() or line.lstrip().startswith("//"):
                continue
            try:
                doc = json.loads(line)
            except json.JSONDecodeError:
                continue
            parsed += 1
            for function in ([doc] if "ops" in doc
                             else doc.get("functions", [])):
                base.add(function["entry"])
    if not parsed:                     # whole-document (non-JSONL) export
        doc = json.loads(args.pcode.read_text(encoding="utf-8"))
        for function in ([doc] if "ops" in doc else doc.get("functions", [])):
            base.add(function["entry"])
    clashes = sorted({e for row in rows for e in row["entries"]} & base)
    if clashes:
        raise ManifestError(
            "supplement entries already exported by the base P-code: "
            + ", ".join(f"{e:#x}" for e in clashes))
    return {"base_pcode_entries": len(base), "row_entries_in_base": clashes}


def reverify_or_drift(inputs: list[Input]) -> None:
    """Drift stop: no output is written when any input changed mid-run."""
    drifted = []
    for frozen in inputs:
        current = frozen.reverify()
        if current is not None:
            drifted.append(f"{frozen.role} {frozen.path} "
                           f"{frozen.sha256[:12]} -> {current[:12]}")
    if drifted:
        raise ManifestError(
            "input drift detected; nothing written. Inputs changed during "
            "authoring (world owner active?):\n  " + "\n  ".join(drifted))


def write_manifest(args, image: dict, rows: list[dict]) -> dict:
    document = {"schema_version": SCHEMA_VERSION,
                "pcode_sha256": args.pcode_state.sha256,
                "meta_sha256": args.meta_state.sha256,
                "image": image,
                "supplements": rows}
    payload = (json.dumps(document, indent=2, ensure_ascii=True) + "\n"
               ).encode("utf-8")
    destination = args.out
    if destination.exists():
        if destination.read_bytes() == payload:
            return {"written": False, "identical": True, "bytes": len(payload)}
        raise ManifestError(
            f"{destination}: already exists with different bytes; the manifest "
            f"is deterministic, so remove the stale file or choose a new --out")
    destination.parent.mkdir(parents=True, exist_ok=True)
    tmp = destination.with_name(destination.name + ".tmp")
    tmp.write_bytes(payload)
    os.replace(tmp, destination)
    return {"written": True, "identical": False, "bytes": len(payload)}


def parse_kv_map(pairs, option: str) -> dict[str, str]:
    mapping: dict[str, str] = {}
    for pair in pairs or []:
        key, sep, value = pair.partition("=")
        if not sep or not key.strip() or not value.strip():
            raise ManifestError(f"{option} expects DIR=VALUE, got {pair!r}")
        mapping[str(Path(key).resolve())] = value
    return mapping


def parse_args(argv) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Author a hash-pinned supplement manifest for "
                    "build_game.py --supplement-manifest from explicitly "
                    "named inputs (no discovery).")
    parser.add_argument("--pcode", type=Path, required=True,
                        help="base P-code export (hashed, never modified)")
    parser.add_argument("--meta", type=Path, required=True,
                        help="base metadata JSON (hashed, never modified)")
    parser.add_argument("--image", type=Path, required=True,
                        help="exact PE image (hashed, identity-checked)")
    parser.add_argument("--recovery", type=Path, action="append", default=[],
                        metavar="DIR",
                        help="accepted recovery group directory containing "
                             "decoded.jsonl; repeatable, order is preserved, "
                             "nothing else is discovered")
    parser.add_argument("--gaps", type=Path, default=None,
                        help="gap export to preserve as first row "
                             f"(default: {CANON_GAPS} when present)")
    parser.add_argument("--no-gaps", action="store_true",
                        help="omit the gap row entirely")
    parser.add_argument("--gaps-evidence", type=Path, default=None,
                        help="evidence file for the gap row (default: the "
                             "gap export itself, hash-pinned)")
    parser.add_argument("--evidence", action="append", default=[],
                        metavar="DIR=PATH",
                        help="override the recovery evidence file for a group")
    parser.add_argument("--description", action="append", default=[],
                        metavar="DIR=TEXT",
                        help="override the provenance description for a group")
    parser.add_argument("--check-base-pcode", action="store_true",
                        help="parse the full base export (~800 MB canonical) "
                             "and reject row entries the base already exports")
    parser.add_argument("--out", type=Path, required=True,
                        help="manifest destination beneath ignored build/")
    args = parser.parse_args(argv)
    args.evidence_map = parse_kv_map(args.evidence, "--evidence")
    args.description_map = parse_kv_map(args.description, "--description")
    if args.no_gaps:
        args.gaps = None
        args.gaps_evidence = None
    elif args.gaps is None and CANON_GAPS.is_file():
        args.gaps = CANON_GAPS
    return args


def main(argv=None) -> int:
    try:
        args = parse_args(argv)
        args.out = args.out.absolute()
        resolved = args.out.resolve()
        if not resolved.is_relative_to(ROOT / "build"):
            raise ManifestError(
                f"--out {args.out} resolves to {resolved}; output is only "
                f"written beneath this worktree's ignored build/")
        if not args.recovery and args.gaps is None:
            raise ManifestError(
                "nothing to pin: name at least one --recovery directory or "
                "keep the default gap row")

        # 1. Freeze every immutable input before reading it for validation.
        inputs, recovery = build_input_set(args)
        by_role = {}
        for frozen in inputs:
            by_role.setdefault(frozen.role, frozen)
        args.pcode_state = by_role["pcode"]
        args.meta_state = by_role["meta"]

        # 2. Validate identity: PE image, inventories, rows, dedupe.
        image = image_identity(Path(by_role["image"].path))
        expected = by_role["image"].sha256
        if image["sha256"] != expected:
            raise ManifestError("image changed while reading")
        rows, dropped = build_rows(args, recovery)

        checks = {"explicit_recovery_directories": [str(g["directory"])
                                                    for g in recovery],
                  "rows": len(rows), "deduplicated": dropped,
                  "pe_identity": {k: image[k] for k in
                                  ("image_base", "machine")}}
        if args.check_base_pcode:
            checks["base_pcode_overlap"] = check_base_pcode(args, rows)

        # 3. Drift stop before any write: every input must be unchanged.
        reverify_or_drift(inputs)

        # 4. Write only into ignored build/, deterministically.
        result = write_manifest(args, image, rows)
        report = {"tool": "tools/recomp/make_recovery_manifest.py",
                  "schema_version": SCHEMA_VERSION, "argv": list(sys.argv[1:]),
                  "manifest": {"path": str(args.out),
                               "sha256": file_sha256(args.out), **result},
                  "inputs": [f.record() for f in inputs],
                  "checks": checks}
        report_path = args.out.with_name(args.out.stem + ".report.json")
        report_path.write_text(json.dumps(report, indent=2) + "\n",
                               encoding="utf-8")
        print(f"manifest: {args.out} ({result['bytes']} bytes, "
              f"{'rewritten' if result['written'] else 'identical rewrite'})")
        print(f"rows: {len(rows)} unique supplements, "
              f"{len(dropped)} deduplicated, "
              f"{len(recovery)} explicit recovery groups, "
              f"gaps {'pinned' if args.gaps is not None else 'omitted'}")
        print(f"report: {report_path}")
        return 0
    except ManifestError as exc:
        print(f"make_recovery_manifest: error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
