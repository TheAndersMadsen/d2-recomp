#!/usr/bin/env python3
"""check_apple_game_identity.py — bounded read-only build-time PE identity check.

Validates, before Apple resource preparation consumes an image, that an
explicitly named private PE executable still matches the identity that was
recorded for it, and that the generated identity header produced by the
game_identity.h convention still describes that same identity. This is the
build-time twin of the runtime Game.exe hash check in apple_platform.m: the
same sha256 convention as TranslatedGame.cmake's D2R_GAME_PE_SHA256 and the
same image-fact conventions as the build report / supplement manifests
(path + sha256 provenance rows, integer image_base/machine).

Inputs are explicit; nothing is inferred and nothing is ever written:

  --executable PATH      private PE image the caller is preparing (required)
  --manifest PATH        identity manifest JSON, schema_version 1 (required)
  --identity-header PATH generated game_identity.h to cross-check (optional;
                         when given it must carry exactly one valid define)
  --json                 machine-readable metadata summary on stdout

Manifest schema (mirrors build_game.py supplement-manifest conventions):

  {
    "schema_version": 1,
    "image": {
      "path": "informational provenance only — never validated, never used
               to infer identity (a file named Game.exe proves nothing)",
      "sha256": "64 lowercase hex characters (required)",
      "size_bytes": 3590120,   // optional; checked against the actual file
      "image_base": 4194304,   // optional; checked against the PE header
      "machine": 332           // optional; checked against the PE header
    }
  }

Identity is content-addressed: only bytes decide. The executable's name,
directory or any version-looking substring of its path is never consulted.

Failure classes and exit codes:
  0  identity verified (executable matches the recorded identity, and the
     identity header when given matches the manifest).
  1  operational error: bad usage, manifest missing/unreadable/not JSON/
     duplicate keys/schema-invalid, or an ambiguous identity header (the
     header carries more than one D2R_GAME_PE_SHA256 define).
  2  missing identity: the executable or header file is absent, not a
     regular file or unreadable, or the header carries no usable
     D2R_GAME_PE_SHA256 define (including the unconfigured @...@ template).
  3  mismatched identity: the executable's actual sha256, size, or
     recorded PE header facts do not match the manifest record.
  4  stale identity: the identity header's define does not match the
     manifest's recorded sha256, so the generated identity and the
     recorded identity come from different images.

When several classes apply, every finding is reported and the exit code
takes the precedence STALE > MISMATCHED > MISSING. Only metadata (paths,
sizes, hashes, findings) is ever printed — never executable bytes. Stdlib
only; no game assets are read other than the explicitly named executable.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

CHUNK = 1 << 20
HEX64 = re.compile(r"^[0-9a-f]{64}$")
HEADER_DEFINE = re.compile(r'^\s*#define\s+D2R_GAME_PE_SHA256\s+"([0-9a-f]{64})"\s*$',
                           re.MULTILINE)

EXIT_OK = 0
EXIT_OPERATIONAL = 1
EXIT_MISSING = 2
EXIT_MISMATCHED = 3
EXIT_STALE = 4

STATUS_EXIT = {"missing": EXIT_MISSING, "mismatched": EXIT_MISMATCHED,
               "stale": EXIT_STALE}

SCHEMA_VERSION = 1
RECORDED_KEYS = ("path", "sha256", "size_bytes", "image_base", "machine")


class OperationalError(Exception):
    """Bad usage, unreadable inputs or a schema-invalid manifest."""


class NoIdentityDefine(LookupError):
    """A present identity header carries no usable D2R_GAME_PE_SHA256."""


def sha256_file(path: Path) -> tuple[str, int]:
    """Stream sha256 and size of a file. Read-only."""
    digest = hashlib.sha256()
    size = 0
    try:
        with path.open("rb") as f:
            while True:
                chunk = f.read(CHUNK)
                if not chunk:
                    break
                digest.update(chunk)
                size += len(chunk)
    except OSError as exc:
        raise OperationalError(f"cannot read {path}: {exc}") from exc
    return digest.hexdigest(), size


def pe_header_facts(path: Path) -> dict:
    """Machine/ImageBase from a PE32 or PE32+ header, or {} when not a PE.

    Bounded struct reads of the DOS and NT headers only; the payload is
    never interpreted. 'not a PE' is a mismatch finding for manifests that
    recorded header facts, and irrelevant for hash-only manifests.
    """
    try:
        size = path.stat().st_size
        if size < 0x40:
            return {}
        with path.open("rb") as f:
            dos = f.read(0x40)
            if dos[:2] != b"MZ":
                return {}
            pe = struct.unpack_from("<I", dos, 0x3C)[0]
            if pe < 0x40 or pe + 56 > size:
                return {}
            f.seek(pe)
            nt = f.read(56)  # signature, COFF, and the fixed optional header
        if nt[:4] != b"PE\0\0":
            return {}
        machine = struct.unpack_from("<H", nt, 4)[0]
        magic = struct.unpack_from("<H", nt, 24)[0]
        if magic == 0x10B:
            return {"machine": machine, "image_base": struct.unpack_from("<I", nt, 52)[0]}
        if magic == 0x20B:
            return {"machine": machine, "image_base": struct.unpack_from("<Q", nt, 48)[0]}
        return {}
    except (OSError, struct.error):
        return {}


def load_manifest(path: Path) -> dict:
    """Parse and schema-check the identity manifest; returns its image block."""
    try:
        raw = path.read_bytes()
    except OSError as exc:
        raise OperationalError(f"cannot read identity manifest {path}: {exc}") from exc

    def unique_object(pairs):
        obj = {}
        for key, value in pairs:
            if key in obj:
                raise OperationalError(f"duplicate JSON key in manifest: {key}")
            obj[key] = value
        return obj

    try:
        doc = json.loads(raw, object_pairs_hook=unique_object)
    except (json.JSONDecodeError, UnicodeDecodeError) as exc:
        raise OperationalError(f"identity manifest is not valid JSON: {exc}") from exc
    if type(doc.get("schema_version")) is not int or doc["schema_version"] != SCHEMA_VERSION:
        raise OperationalError(f"unsupported identity manifest schema_version "
                               f"(expected {SCHEMA_VERSION})")
    image = doc.get("image")
    if not isinstance(image, dict):
        raise OperationalError("identity manifest lacks an image object")
    sha = image.get("sha256")
    if not isinstance(sha, str) or not HEX64.fullmatch(sha):
        raise OperationalError("image.sha256 must be 64 lowercase hex characters")
    if "path" in image and not isinstance(image["path"], str):
        raise OperationalError("image.path must be a string when recorded")
    for key in ("size_bytes", "image_base", "machine"):
        if key in image and type(image[key]) is not int:
            raise OperationalError(f"image.{key} must be an integer when recorded")
    return image


def header_hash(path: Path) -> str:
    """The single D2R_GAME_PE_SHA256 define in a generated identity header.

    Raises OperationalError for an ambiguous header (more than one define);
    a header without any usable define is a missing-identity finding, so it
    is reported by the caller like any other absent artifact.
    """
    try:
        text = path.read_text(errors="replace")
    except OSError as exc:
        raise OperationalError(f"cannot read identity header {path}: {exc}") from exc
    found = HEADER_DEFINE.findall(text)
    if len(found) > 1:
        raise OperationalError(f"ambiguous identity header: {len(found)} "
                               f"D2R_GAME_PE_SHA256 defines in {path}")
    if not found:
        raise NoIdentityDefine(f"identity header carries no D2R_GAME_PE_SHA256 "
                               f"define (unconfigured template?): {path}")
    return found[0]


def validate(executable: Path, manifest: Path,
             header: Path | None) -> tuple[str, list[str], dict]:
    """Run the full contract; returns (status, findings, metadata).

    Status is one of 'ok' | 'missing' | 'mismatched' | 'stale' following the
    documented precedence STALE > MISMATCHED > MISSING. Every discoverable
    finding is reported. Only OperationalError aborts (schema/ambiguity).
    """
    recorded = load_manifest(manifest)
    metadata: dict = {
        "manifest": {"path": str(manifest),
                     "recorded": {key: recorded.get(key) for key in RECORDED_KEYS}},
    }
    findings: list[str] = []
    classes: set[str] = set()

    generated = None
    if header is not None:
        metadata["identity_header"] = {"path": str(header)}
        if not header.is_file():
            classes.add("missing")
            findings.append(f"identity header is missing or not a regular "
                            f"file: {header}")
        else:
            try:
                generated = header_hash(header)
                metadata["identity_header"]["sha256"] = generated
            except NoIdentityDefine as exc:
                classes.add("missing")
                findings.append(str(exc))

    if executable.is_file():
        actual_hash, actual_size = sha256_file(executable)
        metadata["executable"] = {"path": str(executable), "sha256": actual_hash,
                                  "size_bytes": actual_size}
        if actual_hash != recorded["sha256"]:
            classes.add("mismatched")
            findings.append(f"sha256 mismatch: executable {actual_hash} != "
                            f"recorded {recorded['sha256']}")
        if "size_bytes" in recorded and actual_size != recorded["size_bytes"]:
            classes.add("mismatched")
            findings.append(f"size mismatch: executable {actual_size} != "
                            f"recorded {recorded['size_bytes']}")
        if "image_base" in recorded or "machine" in recorded:
            header_facts = pe_header_facts(executable)
            if not header_facts:
                classes.add("mismatched")
                findings.append("executable is not a readable PE image but the "
                                "manifest records image_base/machine facts")
            else:
                for key in ("image_base", "machine"):
                    if key in recorded and header_facts.get(key) != recorded[key]:
                        classes.add("mismatched")
                        findings.append(f"{key} mismatch: executable "
                                        f"{header_facts.get(key)} != "
                                        f"recorded {recorded[key]}")
    else:
        classes.add("missing")
        findings.append(f"executable is missing or not a regular file: {executable}")

    if header is not None and generated is not None and generated != recorded["sha256"]:
        classes.add("stale")
        findings.append(f"stale identity: header define {generated} != "
                        f"manifest sha256 {recorded['sha256']}")

    if not classes:
        return "ok", [], metadata
    status = ("stale" if "stale" in classes else
              "mismatched" if "mismatched" in classes else "missing")
    return status, findings, metadata


def main(argv=None) -> int:
    class Parser(argparse.ArgumentParser):
        """Route usage errors to the documented operational exit code."""
        def error(self, message):
            self.print_usage(sys.stderr)
            print(f"apple game identity: FAIL: {message}", file=sys.stderr)
            raise SystemExit(EXIT_OPERATIONAL)

    parser = Parser(description=__doc__.splitlines()[0])
    parser.add_argument("--executable", type=Path, required=True,
                        help="private PE image to validate (read-only)")
    parser.add_argument("--manifest", type=Path, required=True,
                        help="identity manifest JSON (schema_version 1)")
    parser.add_argument("--identity-header", type=Path,
                        help="generated game_identity.h to cross-check")
    parser.add_argument("--json", action="store_true",
                        help="machine-readable metadata summary on stdout")
    args = parser.parse_args(argv)
    try:
        status, findings, metadata = validate(
            args.executable, args.manifest, args.identity_header)
    except OperationalError as exc:
        if args.json:
            print(json.dumps({"status": "operational", "findings": [str(exc)]},
                             indent=1))
        print(f"apple game identity: FAIL: {exc}", file=sys.stderr)
        return EXIT_OPERATIONAL

    if args.json:
        print(json.dumps({"status": status, "findings": findings, **metadata},
                         indent=1))
    if status == "ok":
        if not args.json:
            detail = ", identity header matches" if args.identity_header else ""
            print(f"apple game identity: OK ({args.executable} matches the "
                  f"recorded identity{detail})")
        return EXIT_OK
    for finding in findings:
        print(f"apple game identity: {status}: {finding}", file=sys.stderr)
    print(f"apple game identity: FAIL ({status})", file=sys.stderr)
    return STATUS_EXIT[status]


if __name__ == "__main__":
    raise SystemExit(main())
