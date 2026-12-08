#!/usr/bin/env python3
"""Build the compact machine-readable READY package manifest (PACKAGES.json).

Reads every docs/fleet/status/*.md, extracts the exact file list under each
owner's "READY TO COMMIT" heading, hashes the live bytes (SHA-256) of each
listed file, and annotates every entry with ownership resolved ONLY against an
explicit machine-readable ownership snapshot given via --roster (default:
build/fleet-wave20/roster.json when present and usable). The tool reads no
roster prose: docs/FLEET_WAVE*.md are not inputs, and no "latest roster" is
inferred from status text, READY lists, or document recency.

Honesty contract (enforced by construction):
  - A READY list is an owner claim. This tool never infers acceptance or
    commit-worthiness from READY text, mtimes, or hashes.
  - Ownership comes only from the explicit snapshot input. Entries whose
    READY claimant differs from the snapshot owner (superseded), paths the
    snapshot does not enumerate (unknown), ambiguous snapshot matches, and
    multi-claimant overlaps are marked staging_blocked.
  - This tool never stages: it performs no git writes of any kind (its only
    git use is a read-only `git rev-parse HEAD` for provenance) and emits no
    staging instruction. Unblocked entries are review input for root alone.
  - SHA-256 values are live-tree measurements taken at generation time; they
    record what bytes exist now, never correctness or acceptance.
  - No builds, no network, Python stdlib only.

Usage:
  python3 tools/fleet_package_manifest.py                  # write docs/fleet/PACKAGES.json
  python3 tools/fleet_package_manifest.py --check          # exit 0 iff regenerated == on-disk
  python3 tools/fleet_package_manifest.py --stdout         # print JSON instead of writing
  python3 tools/fleet_package_manifest.py --roster PATH    # explicit snapshot (else default)
  python3 tools/fleet_package_manifest.py --require-wave 20
  python3 tools/fleet_package_manifest.py --no-default-roster

Snapshot formats accepted (machine-readable only):
  - the orchestrator snapshot ({"tasks": [{"name", "owned": "a, b"}],
    "prior": [{"name", "status"}]}): tasks become active owners with their
    verbatim comma-separated owned paths; tasks without usable owned paths
    are recorded under ignored_tasks (never guessed); prior names are
    recorded status-only (normalised: wave17-20261007-w17-package-manifest-r1
    -> w17-package-manifest) and enumerate no paths;
  - a pre-annotated {"wave": N, "owners": {...}} snapshot;
  - a plain {owner: {"tier", "owned", ...}} mapping.
An optional integer "wave" on the snapshot can be enforced with
--require-wave; a missing or older wave is a hard error under that flag.

Parsing rules (deliberately bounded, see LIMITATIONS in the output):
  - The READY section starts at the first line whose first non-# characters
    are "READY" (a "## READY TO COMMIT" heading or a plain "READY TO
    COMMIT:" line) and ends at the next heading of any level.
  - Only markdown list items ("- item", "* item", "1. item", "1) item") at
    column 0 inside the section are read; fenced (```/~~~) and indented
    code is skipped.
  - From each item only whitespace-separated path-like tokens are kept
    (trailing ",;:)" punctuation is stripped); annotations such as "(new)"
    or "- my delta: ..." are ignored. Items beginning with a backtick code
    span, and items containing a 64-hex sha256 (hash-ledger lines), are
    skipped whole.
  - A token is path-like if it contains "/" and a safe path charset ending
    in a file extension, or is a bare filename with a known source/doc
    extension, or is exactly "Makefile". Tokens under the gitignored build/
    or priv/ trees are always dropped.
"""

from __future__ import annotations

import argparse
import fnmatch
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

SCHEMA = "fleet-packages/2"
TOOL = "tools/fleet_package_manifest.py"
STATUS_DIR = "docs/fleet/status"
DEFAULT_OUT = "docs/fleet/PACKAGES.json"
# Root-owned machine-readable ownership snapshot; read-only input, never
# written by this tool. Used only when --roster is not given.
DEFAULT_SNAPSHOT = "build/fleet-wave20/roster.json"

DISCLAIMER = (
    "READY lists are owner claims, not acceptance and not a commit "
    "instruction; root alone stages and commits. Ownership marks come only "
    "from the explicit machine-readable snapshot given to this tool — never "
    "from roster prose or READY text; unknown, ambiguous, superseded, or "
    "contested ownership is flagged staging_blocked. sha256/bytes are "
    "live-tree measurements at generation time and prove byte presence only. "
    "This tool never stages and holds no staging capability."
)

SNAPSHOT_NOTE = (
    "Ownership marks come only from this explicit machine-readable snapshot; "
    "the tool reads no roster prose and never selects a 'latest' roster "
    "document. tasks[] become active owners with their verbatim owned paths; "
    "prior[] records task names and statuses only and enumerates no paths. "
    "Entries whose READY claimant differs from the snapshot owner, paths the "
    "snapshot does not enumerate, ambiguous snapshot matches, and "
    "multi-claimant READY overlaps are marked staging_blocked; unblocked "
    "entries are still owner claims for root review, never a staging "
    "instruction — this tool cannot stage."
)

LIMITATIONS = [
    "status docs only (docs/fleet/status/*.md); outbox entries are not parsed",
    "only markdown list items inside the READY section are extracted; files "
    "mentioned in prose are deliberately not picked up; items starting with a "
    "backtick code span or carrying a 64-hex sha256 (hash ledgers) are skipped",
    "path tokens must end in a file extension; extensionless directory or "
    "prose tokens are not extracted; tokens under the gitignored build/ and "
    "priv/ trees are dropped by policy",
    "ownership and tiers come only from the explicit snapshot input; the tool "
    "reads no roster prose (docs/FLEET_WAVE*.md are not inputs) and never "
    "infers live status from READY text or document recency; paths the "
    "snapshot does not enumerate are 'unowned' and staging-blocked",
    "staging_blocked marks entries root must not act on from this manifest "
    "alone (unknown/ambiguous ownership, superseded claims, claimant marked "
    "completed in the snapshot prior list, multi-claimant overlap); unblocked "
    "entries remain owner claims for root review — no tool stages",
    "the manifest's own file (when a READY list names it) carries "
    '"self": true instead of a hash and no staging flags — its bytes change '
    "with every generation, so a self-hash would make --check permanently "
    "fail, and it is regenerated at staging time anyway",
    "sha256 equality proves byte presence, never correctness, testing, or "
    "root acceptance; overlap resolution and staging order are root decisions",
]


class SnapshotError(ValueError):
    """The ownership snapshot input is missing, outdated, or unusable."""


def normalize_task_name(raw: str) -> str:
    """wave17-20261007-w17-package-manifest-r1 -> w17-package-manifest."""
    name = raw.strip()
    name = re.sub(r"^wave\d+-\d{8}-", "", name)
    name = re.sub(r"-r\d+$", "", name)
    return name


def load_roster_snapshot(path: Path, root: Path) -> dict:
    """Load a machine-readable ownership snapshot. Raises SnapshotError."""
    try:
        raw_bytes = path.read_bytes()
        raw = json.loads(raw_bytes.decode("utf-8"))
    except (OSError, ValueError) as exc:
        raise SnapshotError(f"unreadable snapshot {path}: {exc}") from exc
    if not isinstance(raw, dict):
        raise SnapshotError(f"snapshot {path} must be a JSON object")

    try:
        source = path.relative_to(root).as_posix()
    except ValueError:
        source = str(path)
    digest = hashlib.sha256(raw_bytes).hexdigest()

    tasks = raw.get("tasks")
    if not isinstance(tasks, list) or not tasks:
        if isinstance(raw.get("owners"), dict):
            snap = as_snapshot(raw)
            snap["source"] = source
            snap["snapshot_sha256"] = digest
            return snap
        raise SnapshotError(f"snapshot {path} has no tasks[] or owners object")

    owners: dict[str, dict] = {}
    ignored: list[dict] = []
    for task in tasks:
        if not isinstance(task, dict):
            raise SnapshotError("snapshot tasks[] entries must be objects")
        name = task.get("name")
        owned = task.get("owned")
        if not isinstance(name, str) or not name.strip():
            raise SnapshotError("snapshot task without a usable name")
        if not isinstance(owned, str) or not owned.strip():
            # Live snapshots may carry pathless lanes; record, never guess.
            ignored.append({
                "name": name.strip(),
                "reason": "owned is not a non-empty string",
            })
            continue
        paths = [p.strip() for p in owned.split(",") if p.strip()]
        bad = [p for p in paths if p.startswith(IGNORED_PREFIXES)]
        if bad:
            ignored.append({
                "name": name.strip(),
                "reason": "owned paths under ignored trees: "
                          + ", ".join(bad),
            })
            continue
        data: dict = {
            "tier": "active",
            "source_text": (
                f"snapshot tasks[{name}].owned, verbatim machine-readable "
                "assignment"
            ),
            "owned": paths,
            "expansion_note": (
                "comma list from the snapshot, verbatim; no prose expansion"
            ),
        }
        if isinstance(task.get("kind"), str):
            data["kind"] = task["kind"]
        owners[name] = data
    if not owners:
        raise SnapshotError(
            f"snapshot {path} has no usable tasks[] entries with owned paths"
        )

    prior: list[dict] = []
    plist = raw.get("prior") or []
    if not isinstance(plist, list):
        raise SnapshotError(f"snapshot {path}: prior must be a list")
    for item in plist:
        if isinstance(item, dict) and isinstance(item.get("name"), str) \
                and item["name"].strip():
            status = item.get("status")
            prior.append({
                "name": normalize_task_name(item["name"]),
                "status": status if isinstance(status, str) else "unknown",
            })

    wave = raw.get("wave")
    return {
        "wave": wave if isinstance(wave, int) else None,
        "source": source,
        "snapshot_sha256": digest,
        "owners": owners,
        "prior": prior,
        "ignored_tasks": ignored,
    }


def as_snapshot(obj, source: str = "inline") -> dict | None:
    """Normalise any accepted snapshot input form; None passes through."""
    if obj is None:
        return None
    if isinstance(obj, dict) and isinstance(obj.get("owners"), dict):
        prior = obj.get("prior") or []
        ignored = obj.get("ignored_tasks") or []
        return {
            "wave": obj.get("wave") if isinstance(obj.get("wave"), int) else None,
            "source": obj.get("source", source),
            "snapshot_sha256": obj.get("snapshot_sha256"),
            "owners": dict(obj["owners"]),
            "prior": [dict(p) for p in prior if isinstance(p, dict)],
            "ignored_tasks": [dict(p) for p in ignored if isinstance(p, dict)],
        }
    # Plain {owner: {"tier","owned",...}} mapping (test/inline form).
    owners: dict[str, dict] = {}
    for name, data in obj.items():
        owners[name] = {
            "tier": data.get("tier", "active"),
            "source_text": data.get("source_text", ""),
            "owned": list(data.get("owned", [])),
            "expansion_note": data.get("expansion_note", ""),
        }
        for extra in ("kind", "inherited_from", "succeeds"):
            if extra in data:
                owners[name][extra] = data[extra]
    return {
        "wave": None,
        "source": source,
        "snapshot_sha256": None,
        "owners": owners,
        "prior": [],
        "ignored_tasks": [],
    }


READY_ANCHOR_RE = re.compile(r"^(?:#{1,6}\s*)?READY\b.*$", re.MULTILINE)
ANY_HEADING_RE = re.compile(r"^#{1,6}\s", re.MULTILINE)
FENCE_RE = re.compile(r"^\s*(?:```|~~~)")
BULLET_RE = re.compile(r"^(?:[-*+]|\d+[.)])\s+(.+)$")
BARE_FILE_RE = re.compile(
    r"^[A-Za-z0-9_][A-Za-z0-9_+-]*\.(c|h|py|md|json|jsonl|toml|txt|sh|yml|yaml)$"
)
PATH_TOKEN_RE = re.compile(r"^[A-Za-z0-9.][A-Za-z0-9_./+-]*$")
SLASHED_FILE_RE = re.compile(r"^[A-Za-z0-9.][A-Za-z0-9_./+-]*\.[A-Za-z0-9]+$")
SHA256_RE = re.compile(r"^[0-9a-f]{64}$", re.IGNORECASE)
TOKEN_STRIP = "`'\"(),;:"
# Gitignored output/private trees are never package files (FLEET.md rule 3),
# so tokens under them are dropped even when a bullet mentions one mid-text.
IGNORED_PREFIXES = ("build/", "priv/")


def is_path_token(token: str) -> bool:
    """True for repo-path-like tokens; rejects annotations and command words."""
    tok = token.strip(TOKEN_STRIP)
    if tok == "Makefile":
        return True
    if not tok or not PATH_TOKEN_RE.fullmatch(tok):
        return False
    if tok.startswith(IGNORED_PREFIXES):
        return False
    if "/" in tok:
        return SLASHED_FILE_RE.fullmatch(tok) is not None
    return BARE_FILE_RE.fullmatch(tok) is not None


def extract_ready_paths(text: str) -> list[str] | None:
    """Extract the READY file list. None if the doc has no READY anchor."""
    head = READY_ANCHOR_RE.search(text)
    if head is None:
        return None
    body = text[head.end():]
    nxt = ANY_HEADING_RE.search(body)
    if nxt is not None:
        body = body[: nxt.start()]
    found: list[str] = []
    in_fence = False
    for line in body.splitlines():
        if FENCE_RE.match(line):
            in_fence = not in_fence
            continue
        if in_fence:
            continue
        if line[:4] == "    " or line[:1] in ("\t", ""):
            continue  # indented code / blank
        item = BULLET_RE.match(line)
        if item is None:
            continue  # prose is never scanned
        item_text = item.group(1).strip()
        if item_text.startswith("`"):
            continue  # backticked verify command, not a file list item
        tokens = item_text.split()
        if any(SHA256_RE.fullmatch(t) for t in tokens):
            continue  # hash-ledger line (sha256 table), not a file list item
        for token in tokens:
            if is_path_token(token):
                found.append(token.strip(TOKEN_STRIP))
    seen: set[str] = set()
    ordered = [p for p in found if not (p in seen or seen.add(p))]
    return ordered


def match_owners(path: str, owners: dict[str, dict]) -> list[str]:
    """All snapshot owners whose patterns match path, sorted. 0/1/many."""
    return [
        owner for owner in sorted(owners)
        if any(fnmatch.fnmatchcase(path, pattern)
               for pattern in owners[owner]["owned"])
    ]


def git_head(root: Path) -> str | None:
    try:
        proc = subprocess.run(
            ["git", "rev-parse", "HEAD"],
            cwd=str(root), capture_output=True, text=True, timeout=10,
        )
    except (OSError, subprocess.SubprocessError):
        return None
    return proc.stdout.strip() if proc.returncode == 0 else None


def build_manifest(
    root: Path, snapshot=None, require_wave: int | None = None,
    manifest_out: str | None = None,
) -> dict:
    """Build the manifest dict for the repo at root (read-only).

    snapshot: explicit machine-readable ownership snapshot (any form accepted
    by as_snapshot). Without it, nothing is marked owned and every entry is
    staging-blocked as ownership-unknown — the tool never guesses.

    require_wave: when set, the snapshot must declare exactly this integer
    wave; a missing or older wave raises SnapshotError (outdated snapshot).

    manifest_out: repo-relative path of the manifest file itself, if it is
    among the parsed READY files. Its own entry is emitted with "self": true
    and no hash — the file's bytes change with every generation, so a
    self-hash would make --check permanently fail (bootstrap paradox).
    """
    root = root.resolve()
    snap = as_snapshot(snapshot)
    if require_wave is not None:
        if snap is None:
            raise SnapshotError(
                "require_wave given but no ownership snapshot input"
            )
        if snap["wave"] is None:
            raise SnapshotError(
                f"snapshot declares no wave (required {require_wave})"
            )
        if snap["wave"] != require_wave:
            raise SnapshotError(
                f"outdated snapshot wave {snap['wave']} "
                f"(required {require_wave})"
            )
    owners = snap["owners"] if snap is not None else {}
    completed_priors = {
        p["name"] for p in (snap["prior"] if snap is not None else [])
        if p.get("status") == "completed"
    }
    status_dir = root / STATUS_DIR

    # Pass 1: parse READY lists.
    claims: dict[str, list[str]] = {}
    by_path: dict[str, list[str]] = {}
    no_ready: list[str] = []
    empty_ready: list[str] = []
    duplicates = 0

    for status_file in sorted(status_dir.glob("*.md")):
        owner = status_file.stem
        text = status_file.read_text(encoding="utf-8", errors="replace")
        paths = extract_ready_paths(text)
        if paths is None:
            no_ready.append(owner)
            continue
        if not paths:
            empty_ready.append(owner)
            continue
        unique: list[str] = []
        for path in paths:
            if path in unique:
                duplicates += 1
            else:
                unique.append(path)
        claims[owner] = unique
        for path in unique:
            by_path.setdefault(path, []).append(owner)

    # Pass 2: entries with full knowledge of claims (overlap needs pass 1).
    packages: dict[str, dict] = {}
    missing: list[dict] = []
    active_claims: list[dict] = []
    superseded: list[dict] = []
    hashed = 0
    blocked_paths: set[str] = set()
    unblocked_paths: set[str] = set()

    for owner in sorted(claims):
        entries = []
        for path in sorted(claims[owner]):
            target = root / path
            matching = match_owners(path, owners)
            entry: dict = {"path": path}
            reasons: list[str] = []

            if manifest_out is not None and path == manifest_out:
                # Never hashed, never staging-flagged: regenerated at
                # staging time (see LIMITATIONS).
                entry["self"] = True
                if len(matching) == 1:
                    entry["active_owner"] = matching[0]
                entries.append(entry)
                continue

            if target.is_file():
                data = target.read_bytes()
                entry["sha256"] = hashlib.sha256(data).hexdigest()
                entry["bytes"] = len(data)
                hashed += 1
            else:
                entry["missing"] = True
                missing.append({"owner": owner, "path": path})

            if snap is None:
                entry["ownership"] = "unowned"
                reasons.append(
                    "ownership-unknown: no ownership snapshot input"
                )
            elif len(matching) == 1:
                active = matching[0]
                entry["ownership"] = "snapshot-active"
                entry["active_owner"] = active
                active_claims.append({
                    "path": path, "ready_owner": owner, "active_owner": active,
                })
                if owner != active:
                    inherited = owners[active].get("inherited_from") or []
                    via = (
                        f" (inherited via {', '.join(sorted(inherited))})"
                        if inherited else ""
                    )
                    reasons.append(
                        f"superseded-claim: snapshot owner is {active}{via}"
                    )
                    superseded.append({
                        "path": path,
                        "ready_owner": owner,
                        "active_owner": active,
                    })
            elif len(matching) > 1:
                entry["ownership"] = "snapshot-ambiguous"
                reasons.append(
                    "ownership-ambiguous: snapshot claims by "
                    + ", ".join(matching)
                )
            else:
                entry["ownership"] = "unowned"
                reasons.append(
                    "ownership-unknown: no snapshot owner claims this path"
                )

            if owner in completed_priors and entry.get("active_owner") != owner:
                reasons.append(
                    f"claimant-completed: {owner} is marked completed in the "
                    "snapshot prior list"
                )

            claimants = by_path[path]
            if len(claimants) > 1:
                others = [c for c in sorted(claimants) if c != owner]
                reasons.append("ready-overlap: also claimed by "
                               + ", ".join(others))

            if reasons:
                entry["staging_blocked"] = True
                entry["staging_block_reasons"] = sorted(reasons)
                blocked_paths.add(path)
            else:
                entry["staging_blocked"] = False
                unblocked_paths.add(path)
            entries.append(entry)
        packages[owner] = {
            "status": f"{STATUS_DIR}/{owner}.md",
            "ready": entries,
        }

    overlap = [
        {"path": path, "owners": sorted(owners_)}
        for path, owners_ in sorted(by_path.items())
        if len(owners_) > 1
    ]

    roster_block = None
    if snap is not None:
        owner_blocks = {}
        for name, data in sorted(snap["owners"].items()):
            block = {
                "tier": data["tier"],
                "source_text": data["source_text"],
                "owned": sorted(data["owned"]),
                "expansion_note": data["expansion_note"],
            }
            for extra in ("kind", "inherited_from", "succeeds"):
                if extra in data:
                    value = data[extra]
                    block[extra] = sorted(value) if isinstance(value, list) \
                        else value
            owner_blocks[name] = block
        roster_block = {
            "source": snap["source"],
            "wave": snap["wave"],
            "snapshot_sha256": snap["snapshot_sha256"],
            "note": SNAPSHOT_NOTE,
            "owners": owner_blocks,
            "prior": sorted(
                snap["prior"], key=lambda p: (p["name"], p.get("status", ""))
            ),
            "ignored_tasks": sorted(
                snap.get("ignored_tasks", []),
                key=lambda p: (p["name"], p.get("reason", "")),
            ),
        }

    return {
        "schema": SCHEMA,
        "tool": TOOL,
        "git_head": git_head(root),
        "disclaimer": DISCLAIMER,
        "roster": roster_block,
        "packages": {owner: packages[owner] for owner in sorted(packages)},
        "warnings": {
            "missing": sorted(missing, key=lambda m: (m["path"], m["owner"])),
            "ready_overlap": overlap,
            "active_owner_claims": sorted(
                active_claims, key=lambda a: (a["path"], a["ready_owner"])
            ),
            "superseded_claims": sorted(
                superseded, key=lambda a: (a["path"], a["ready_owner"])
            ),
        },
        "counts": {
            "status_files_scanned": len(no_ready)
            + len(empty_ready)
            + len(packages),
            "packages_with_ready_files": len(packages),
            "ready_file_entries": sum(
                len(p["ready"]) for p in packages.values()
            ),
            "files_hashed": hashed,
            "missing_files": len(missing),
            "overlap_paths": len(overlap),
            "active_owner_marked": len(active_claims),
            "superseded_claims": len(superseded),
            "staging_blocked_paths": len(blocked_paths),
            "staging_unblocked_paths": len(unblocked_paths),
            "snapshot_owner_lanes": len(owners),
            "in_owner_duplicates": duplicates,
            "status_without_ready_section": sorted(no_ready),
            "status_with_empty_ready": sorted(empty_ready),
        },
        "limitations": LIMITATIONS,
    }


def render_json(manifest: dict) -> str:
    return json.dumps(
        manifest, indent=1, sort_keys=True, ensure_ascii=True
    ) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--root", default=".", help="repository root (default: script's repo)"
    )
    parser.add_argument(
        "--out", default=DEFAULT_OUT, help="manifest path to write/check"
    )
    parser.add_argument(
        "--stdout", action="store_true", help="print JSON instead of writing"
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="exit 0 iff regenerated JSON equals the on-disk manifest",
    )
    parser.add_argument(
        "--roster", default=None,
        help="machine-readable ownership snapshot JSON "
             f"(default: {DEFAULT_SNAPSHOT} when present)",
    )
    parser.add_argument(
        "--no-default-roster", action="store_true",
        help="never auto-load the default snapshot; run snapshot-less",
    )
    parser.add_argument(
        "--require-wave", type=int, default=None,
        help="fail (exit 2) unless the snapshot declares exactly this wave",
    )
    args = parser.parse_args(argv)

    root = Path(args.root).resolve()

    snap = None
    roster_arg = args.roster
    if roster_arg is None and not args.no_default_roster \
            and (root / DEFAULT_SNAPSHOT).is_file():
        roster_arg = DEFAULT_SNAPSHOT
    if roster_arg is not None:
        snap_path = Path(roster_arg)
        if not snap_path.is_absolute():
            snap_path = root / snap_path
        try:
            snap = load_roster_snapshot(snap_path, root)
        except SnapshotError as exc:
            if args.roster is not None:
                print(f"SNAPSHOT ERROR: {exc}", file=sys.stderr)
                return 2
            print(
                f"SNAPSHOT WARNING: default {DEFAULT_SNAPSHOT} unusable "
                f"({exc}); continuing without an ownership snapshot — every "
                "entry will be staging-blocked as ownership-unknown",
                file=sys.stderr,
            )
            snap = None

    try:
        manifest = build_manifest(
            root, snapshot=snap, require_wave=args.require_wave,
            manifest_out=args.out,
        )
    except SnapshotError as exc:
        print(f"SNAPSHOT ERROR: {exc}", file=sys.stderr)
        return 2
    rendered = render_json(manifest)
    counts = manifest["counts"]

    if args.stdout:
        sys.stdout.write(rendered)
        return 0

    out_path = root / args.out
    if args.check:
        if not out_path.is_file():
            print(f"CHECK FAIL: {args.out} does not exist", file=sys.stderr)
            return 1
        on_disk = out_path.read_text(encoding="utf-8")
        if on_disk == rendered:
            print(
                f"CHECK PASS: {args.out} matches live tree "
                f"({counts['packages_with_ready_files']} packages, "
                f"{counts['files_hashed']} files hashed, "
                f"{counts['missing_files']} missing, "
                f"{counts['overlap_paths']} overlap, "
                f"{counts['active_owner_marked']} active-owner marked, "
                f"{counts['staging_blocked_paths']} staging-blocked paths)"
            )
            return 0
        print(f"CHECK FAIL: {args.out} is stale vs the live tree", file=sys.stderr)
        return 1

    out_path.write_text(rendered, encoding="utf-8")
    print(
        f"wrote {args.out}: "
        f"{counts['packages_with_ready_files']} packages, "
        f"{counts['files_hashed']} files hashed, "
        f"{counts['missing_files']} missing, "
        f"{counts['overlap_paths']} overlap warnings, "
        f"{counts['active_owner_marked']} active-owner marked, "
        f"{counts['staging_blocked_paths']} staging-blocked paths"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
