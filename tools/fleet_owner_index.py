#!/usr/bin/env python3
"""Explicit ownership index for the active fleet (w35-owner-refresh).

Answers one small question read-only: which agent owns which path right
now, and is the explicit ownership manifest internally consistent? The
point is to prevent shared-build status collisions and stale owner
handoffs: before touching a file, check the index; before handing work
over, check the handoff is recorded and not stale.

Honesty contract (enforced by construction):
  - The index is exactly the explicit manifest. Liveness is never
    inferred from docs/fleet prose, status/outbox files, "READY TO
    COMMIT" markers, mtimes or file presence: an agent is active exactly
    when the manifest lists it, and a path is owned exactly when the
    manifest lists it under that agent.
  - Superseded owners are reported only when the manifest explicitly
    names them in a successor's "supersedes" list. The tool never
    guesses successions from wave numbers, names, dates or absence.
  - Exact duplicate claims (the same owned path claimed by two or more
    owners) are detected and reported as conflicts, per path, naming
    every claiming agent. --check fails on any conflict.
  - Stale handoffs are detected only from explicit data: a "supersedes"
    name that is itself still an active manifest owner means the
    handoff never completed, and is reported as a stale_successor
    conflict.
  - Presence of an owned path in the tree is observed (one stat() per
    listed path) but absence is not a conflict: wave workers
    legitimately create their files during their task.
  - Read-only over the repository: owned paths are only stat()ed. The
    only file ever written is the output JSON (private build/ output by
    default, or --stdout for no writes at all). No subprocesses, no
    builds, no network, no polling, no agent/tool actions.
  - Python stdlib only.

Manifest shape (see --print-manifest for the authored fleet roster):
  {
    "schema": "fleet-owner-index/1",
    "note": "...",
    "owners": [
      {
        "agent": "w33-combat-observation",  # required, unique
        "wave": 33,                          # required integer
        "role": "boot/canonical (sole)",     # required
        "owned": ["build/game/..."],         # required, unique safe paths
        "task": "node:delegated-task:...",   # required, verbatim roster id
        "supersedes": ["w32-bridge-exit"],   # optional, explicit only
        "source": "docs/FLEET_WAVE33.md",    # required provenance
        "notes": "..."                       # optional
      }
    ],
    "superseded": [                          # optional, explicit history only
      {
        "agent": "w32-bridge-exit",          # required, must NOT be active
        "task": "node:delegated-task:...",   # required, old roster id kept
        "source": "docs/FLEET_WAVE32.md",    # required provenance
        "superseded_by": "w33-combat-observation"  # required, active owner
      }
    ]
  }

The optional "superseded" section preserves the old terminal owners'
verbatim delegated-task ids as provenance when a roster explicitly
names a successor. It never makes a predecessor active again: every
recorded agent must be absent from "owners", every "superseded_by"
must be an active owner whose "supersedes" lists the same agent, and
the succession output carries the old task id forward.

Usage:
  python3 tools/fleet_owner_index.py                  # embedded roster, private JSON out
  python3 tools/fleet_owner_index.py --check          # exit 0 iff no conflicts
  python3 tools/fleet_owner_index.py --stdout         # print JSON, write nothing
  python3 tools/fleet_owner_index.py --manifest PATH  # explicit JSON input roster
  python3 tools/fleet_owner_index.py --out PATH       # exact output file (else unique run dir)
  python3 tools/fleet_owner_index.py --print-manifest

Exit codes: 0 ok (or no conflicts under --check), 2 usage/validation
error, 3 --check found conflicts.
"""

from __future__ import annotations

import argparse
import json
import random
import string
import sys
import time
from pathlib import Path

SCHEMA = "fleet-owner-index/1"
TOOL = "tools/fleet_owner_index.py"
DEFAULT_OUT_PARENT = Path("build/w35-owner-refresh/owner-index")

# Verbatim delegated-task id prefixes. The delegated-task MCP instance
# changed between wave 33 and wave 34, so the rosters carry two distinct
# ids; each roster entry (and preserved history record) uses the prefix
# exactly as its source roster states it.
_TASK_PREFIX_W31_33 = (
    "node:delegated-task:command%3Amcp%3A"
    "76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3A"
)
_TASK_PREFIX_W34_35 = (
    "node:delegated-task:command%3Amcp%3A"
    "c428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3A"
)


def _task(suffix: str) -> str:
    """Wave 31-33 roster task id (legacy delegated-task instance)."""
    return _TASK_PREFIX_W31_33 + suffix


def _task_w34(suffix: str) -> str:
    """Wave 34/35 roster task id (current delegated-task instance)."""
    return _TASK_PREFIX_W34_35 + suffix


# Authored active-owner roster, transcribed from the authoritative root
# rosters docs/FLEET_WAVE34.md and docs/FLEET_WAVE35.md (owned lines,
# succession lines and verbatim task ids) plus the owners those rosters'
# headers name as retained (w33-combat-observation boot/canonical,
# w33-runtime-prepare new module) and w31-headers-next, which the
# wave-35 orchestrator brief names as an active owner with its path set
# recorded in docs/FLEET_WAVE31.md. Nothing here was inferred: every
# entry cites its roster in "source", every succession is an explicit
# roster sentence, and workers absent from those rosters/brief are
# deliberately not listed (absence is not an abandonment claim).
# Retired terminal owners whose successor a roster names explicitly are
# preserved with their old task ids under "superseded" below.
DEFAULT_MANIFEST = {
    "schema": SCHEMA,
    "note": (
        "Explicit active-owner roster only. Liveness is never inferred "
        "from docs/fleet prose, status/outbox files, READY markers, "
        "mtimes or file presence. Extend by editing this manifest or "
        "passing --manifest JSON; never by autodetection."
    ),
    "owners": [
        # ---- wave 35 (docs/FLEET_WAVE35.md) ----
        {
            "agent": "w35-thread-membership",
            "wave": 35,
            "role": "guest thread membership (winshim production)",
            "owned": [
                "runtime/src/winshim.c",
                "runtime/include/d2r/winshim.h",
                "tests/astra_wave35/thread_membership_test.c",
                "docs/fleet/THREAD_MEMBERSHIP.md",
            ],
            "task": _task_w34("wave35-20261007-w35-thread-membership-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE35.md",
            "notes": (
                "Retained guest execution membership in winshim with "
                "targeted diff; preserves inherited winshim fixes. "
                "w33-runtime-prepare stays a separate pre-entry new "
                "module; this owner documents the new API for future "
                "adoption without editing it."
            ),
        },
        {
            "agent": "w35-exit-boundary-design",
            "wave": 35,
            "role": "exit boundary review (read-only production)",
            "owned": [
                "docs/fleet/PROCESS_EXIT_BOUNDARY.md",
                "tests/astra_wave35/exit_callback_lock_test.c",
            ],
            "task": _task_w34("wave35-20261007-w35-exit-boundary-design-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE35.md",
            "notes": (
                "ExitProcess same-thread unwind feasibility with locks/"
                "dispatch cleanup. Production read-only: active "
                "w35-thread-membership owns winshim, w33-runtime-prepare "
                "owns its new module."
            ),
        },
        {
            "agent": "w35-owner-refresh",
            "wave": 35,
            "role": "ownership index",
            "owned": [
                "tools/fleet_owner_index.py",
                "tests/astra_wave33/test_fleet_owner_index.py",
                "docs/fleet/OWNER_INDEX.md",
            ],
            "task": _task_w34("wave35-20261007-w35-owner-refresh-r1"),
            "supersedes": ["w33-ownership-index"],
            "source": "docs/FLEET_WAVE35.md",
        },
        {
            "agent": "w35-ci-media-preflight",
            "wave": 35,
            "role": "CI media lanes preflight",
            "owned": [
                ".github/workflows/ci.yml",
                "tests/astra_wave35/test_ci_media_lanes.py",
                "docs/fleet/CI_MEDIA_LANES.md",
            ],
            "task": _task_w34("wave35-20261007-w35-ci-media-preflight-r1"),
            "supersedes": ["w28-ci-next"],
            "source": "docs/FLEET_WAVE35.md",
        },
        {
            "agent": "w35-source-only-smoke",
            "wave": 35,
            "role": "source-only smoke recipe",
            "owned": [
                "tests/astra_wave35/test_source_only_smoke.py",
                "docs/fleet/SOURCE_ONLY_SMOKE.md",
            ],
            "task": _task_w34("wave35-20261007-w35-source-only-smoke-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE35.md",
        },
        # ---- wave 34 (docs/FLEET_WAVE34.md) ----
        {
            "agent": "w34-audio-contracts",
            "wave": 34,
            "role": "DSOUND production contract metadata",
            "owned": [
                "metadata/win32-import-contracts.json",
                "tests/astra_wave34/test_dsound_contracts.py",
                "docs/fleet/DSOUND_CONTRACT_ACTIVATION.md",
            ],
            "task": _task_w34("wave34-20261007-w34-audio-contracts-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE34.md",
            "notes": (
                "Metadata integration only; no sound-enabled boot and no "
                "generated shared archive or boot registration edits."
            ),
        },
        {
            "agent": "w34-cine-playback-adapter",
            "wave": 34,
            "role": "cine playback binding",
            "owned": [
                "platform/host/cine_binding.c",
                "platform/host/cine_binding.h",
                "tests/astra_wave34/cine_playback_binding_test.c",
                "docs/fleet/CINE_PLAYBACK_BINDING.md",
            ],
            "task": _task_w34("wave34-20261007-w34-cine-playback-adapter-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE34.md",
            "notes": (
                "Opt-in binding integration only; does not edit "
                "audio_stub/runtime or the decoder bridge."
            ),
        },
        {
            "agent": "w34-guest-thread-lifetime",
            "wave": 34,
            "role": "guest thread lifetime review",
            "owned": [
                "docs/fleet/GUEST_THREAD_LIFETIME.md",
                "tests/astra_wave34/guest_thread_lifetime_test.c",
            ],
            "task": _task_w34("wave34-20261007-w34-guest-thread-lifetime-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE34.md",
        },
        {
            "agent": "w34-build-media-lanes",
            "wave": 34,
            "role": "build rules (sole)",
            "owned": [
                "Makefile",
                "tools/check_all.sh",
                "docs/BUILD.md",
                "docs/fleet/FLEET_STATUS.md",
            ],
            "task": _task_w34("wave34-20261007-w34-build-media-lanes-r1"),
            "supersedes": ["w32-build-finish"],
            "source": "docs/FLEET_WAVE34.md",
            "notes": (
                "Succeeds completed w32-build-finish as sole build-rules "
                "owner (roster sentence). Owns the aggregate under "
                "build/privatebuild/aggregate; others must not duplicate "
                "or re-aggregate it."
            ),
        },
        {
            "agent": "w34-acceptance-snapshot",
            "wave": 34,
            "role": "acceptance index",
            "owned": [
                "tools/fleet_acceptance_index.py",
                "tests/astra_wave29/test_fleet_acceptance_index.py",
                "docs/fleet/ACCEPTANCE_INDEX.md",
            ],
            "task": _task_w34("wave34-20261007-w34-acceptance-snapshot-r1"),
            "supersedes": ["w32-acceptance-refresh"],
            "source": "docs/FLEET_WAVE34.md",
        },
        {
            "agent": "w34-gallery-bloodmoor",
            "wave": 34,
            "role": "progress gallery",
            "owned": [
                "tools/fleet_progress_gallery.py",
                "tests/test_fleet_progress_gallery.py",
                "docs/fleet/PROGRESS_IMAGES.md",
            ],
            "task": _task_w34("wave34-20261007-w34-gallery-bloodmoor-r1"),
            "supersedes": ["w32-gallery-current"],
            "source": "docs/FLEET_WAVE34.md",
        },
        {
            "agent": "w34-commit-closure-check",
            "wave": 34,
            "role": "packaging closure check",
            "owned": [
                "tests/astra_wave34/test_packaging_closure.py",
                "docs/fleet/PACKAGING_CLOSURE_CHECK.md",
            ],
            "task": _task_w34("wave34-20261007-w34-commit-closure-check-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE34.md",
        },
        # ---- wave 33 owners retained by the wave-34/35 headers ----
        {
            "agent": "w33-combat-observation",
            "wave": 33,
            "role": "boot/canonical (sole)",
            "owned": [
                "build/game/libgame114b.a",
            ],
            "task": _task("wave33-20261007-w33-combat-observation-r1"),
            "supersedes": ["w32-bridge-exit"],
            "source": "docs/FLEET_WAVE33.md",
            "notes": (
                "Sole boot/canonical successor to completed "
                "w32-bridge-exit (roster sentence); wave-34/35 headers "
                "confirm boot/canonical remains here. Rebuilds the "
                "shared archive (docs/fleet/README.md gives that right "
                "to the boot owner only); everyone else links it "
                "read-only or builds a private copy under build/<agent>/. "
                "Owns no tracked production source paths."
            ),
        },
        {
            "agent": "w33-runtime-prepare",
            "wave": 33,
            "role": "runtime prepare module (new module only)",
            "owned": [
                "platform/host/game_runtime.c",
                "platform/host/game_runtime.h",
                "tests/astra_wave33/game_runtime_prepare_test.c",
                "docs/fleet/GAME_RUNTIME_PREPARE.md",
            ],
            "task": _task("wave33-20261007-w33-runtime-prepare-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE33.md",
            "notes": (
                "New loaded-PE prepare/retire module only; NOT boot. "
                "Sole boot/canonical ownership stays with "
                "w33-combat-observation (wave-34/35 headers)."
            ),
        },
        # ---- retained active owner named by the wave-35 brief ----
        {
            "agent": "w31-headers-next",
            "wave": 31,
            "role": "public header checker",
            "owned": [
                "tests/astra_wave21/public_header_verify.py",
                "docs/fleet/PUBLIC_HEADER_VERIFICATION.md",
            ],
            "task": _task("wave31-20261007-w31-headers-next-r1"),
            "supersedes": [],
            "source": "docs/FLEET_WAVE31.md",
            "notes": (
                "Retained active per wave-35 orchestrator brief. Its "
                "predecessor wave-25 checker is described only as "
                "'completed' without a name, so no supersedes claim is "
                "recorded."
            ),
        },
    ],
    # Terminal owners whose successor a roster names explicitly. Their
    # verbatim task ids are preserved as provenance; none of them is an
    # active owner (an active predecessor would be a stale_successor
    # conflict, and a history record naming an active owner is a
    # validation error).
    "superseded": [
        {
            "agent": "w32-bridge-exit",
            "task": _task("wave32-20261007-w32-bridge-exit-r1"),
            "source": "docs/FLEET_WAVE32.md",
            "superseded_by": "w33-combat-observation",
        },
        {
            "agent": "w32-build-finish",
            "task": _task("wave32-20261007-w32-build-finish-r1"),
            "source": "docs/FLEET_WAVE32.md",
            "superseded_by": "w34-build-media-lanes",
        },
        {
            "agent": "w32-acceptance-refresh",
            "task": _task("wave32-20261007-w32-acceptance-refresh-r1"),
            "source": "docs/FLEET_WAVE32.md",
            "superseded_by": "w34-acceptance-snapshot",
        },
        {
            "agent": "w32-gallery-current",
            "task": _task("wave32-20261007-w32-gallery-current-r1"),
            "source": "docs/FLEET_WAVE32.md",
            "superseded_by": "w34-gallery-bloodmoor",
        },
        {
            "agent": "w33-ownership-index",
            "task": _task("wave33-20261007-w33-ownership-index-r1"),
            "source": "docs/FLEET_WAVE33.md",
            "superseded_by": "w35-owner-refresh",
        },
        {
            "agent": "w28-ci-next",
            "task": _task("wave28-20261007-w28-ci-next-r1"),
            "source": "docs/FLEET_WAVE28.md",
            "superseded_by": "w35-ci-media-preflight",
        },
    ],
}


class ManifestError(ValueError):
    """The provided manifest is not a valid explicit ownership roster."""


def _safe_rel(path: str) -> Path:
    p = Path(path)
    if p.is_absolute() or ".." in p.parts or not p.parts:
        raise ManifestError(f"unsafe owned path: {path!r}")
    return p


def validate_manifest(manifest: object) -> list[dict]:
    """Reject anything that is not an explicit, fully attributed roster."""
    if not isinstance(manifest, dict) or manifest.get("schema") != SCHEMA:
        raise ManifestError(f"manifest schema must be {SCHEMA!r}")
    owners = manifest.get("owners")
    if not isinstance(owners, list) or not owners:
        raise ManifestError("manifest must carry a non-empty 'owners' list")
    seen_agents: set[str] = set()
    for i, owner in enumerate(owners):
        if not isinstance(owner, dict):
            raise ManifestError(f"owner #{i}: entry must be an object")
        agent = owner.get("agent")
        if not isinstance(agent, str) or not agent.strip():
            raise ManifestError(
                f"owner #{i}: missing 'agent' (every owned path needs a named owner)"
            )
        where = f"owner {agent!r}"
        if agent in seen_agents:
            raise ManifestError(f"{where}: duplicate agent entry (ownership is exclusive)")
        seen_agents.add(agent)
        if not isinstance(owner.get("role"), str) or not owner["role"].strip():
            raise ManifestError(f"{where}: missing 'role'")
        if not isinstance(owner.get("wave"), int) or isinstance(owner.get("wave"), bool):
            raise ManifestError(f"{where}: missing integer 'wave'")
        if not isinstance(owner.get("task"), str) or not owner["task"].strip():
            raise ManifestError(f"{where}: missing verbatim roster 'task' id")
        if not isinstance(owner.get("source"), str) or not owner["source"].strip():
            raise ManifestError(f"{where}: missing 'source' (roster provenance required)")
        owned = owner.get("owned")
        if not isinstance(owned, list) or not owned:
            raise ManifestError(f"{where}: 'owned' must be a non-empty path list")
        seen_paths: set[str] = set()
        for path in owned:
            if not isinstance(path, str):
                raise ManifestError(f"{where}: owned paths must be strings")
            rel = str(_safe_rel(path))
            if rel in seen_paths:
                raise ManifestError(f"{where}: duplicate owned path {path!r}")
            seen_paths.add(rel)
        supersedes = owner.get("supersedes", [])
        if not isinstance(supersedes, list):
            raise ManifestError(f"{where}: 'supersedes' must be a list when present")
        for old in supersedes:
            if not isinstance(old, str) or not old.strip():
                raise ManifestError(f"{where}: 'supersedes' entries must be non-empty strings")
            if old == agent:
                raise ManifestError(f"{where}: cannot supersede itself")
        if "notes" in owner and not isinstance(owner["notes"], str):
            raise ManifestError(f"{where}: 'notes' must be a string when present")

    superseded_by = {
        owner["agent"]: list(owner.get("supersedes", [])) for owner in owners
    }
    seen_history: set[str] = set()
    history = manifest.get("superseded", [])
    if history == [] and "superseded" not in manifest:
        return owners
    if not isinstance(history, list):
        raise ManifestError("'superseded' must be a list when present")
    for i, record in enumerate(history):
        if not isinstance(record, dict):
            raise ManifestError(f"superseded #{i}: entry must be an object")
        agent = record.get("agent")
        if not isinstance(agent, str) or not agent.strip():
            raise ManifestError(
                f"superseded #{i}: missing 'agent' (history records need a name)"
            )
        where = f"superseded record {agent!r}"
        if agent in seen_agents:
            raise ManifestError(
                f"{where}: recorded as superseded but still an active owner "
                "(the handoff never completed; fix the manifest)"
            )
        if agent in seen_history:
            raise ManifestError(f"{where}: duplicate history record")
        seen_history.add(agent)
        if not isinstance(record.get("task"), str) or not record["task"].strip():
            raise ManifestError(
                f"{where}: missing verbatim roster 'task' id (provenance is preserved, never dropped)"
            )
        if not isinstance(record.get("source"), str) or not record["source"].strip():
            raise ManifestError(f"{where}: missing 'source' (roster provenance required)")
        by = record.get("superseded_by")
        if not isinstance(by, str) or not by.strip():
            raise ManifestError(f"{where}: missing 'superseded_by' (successor required)")
        if by == agent:
            raise ManifestError(f"{where}: cannot be superseded by itself")
        if by not in seen_agents:
            raise ManifestError(
                f"{where}: 'superseded_by' {by!r} is not an active owner in this manifest"
            )
        if agent not in superseded_by[by]:
            raise ManifestError(
                f"{where}: successor {by!r} does not list {agent!r} in its "
                "explicit 'supersedes' (succession must be explicit in both places)"
            )
    return owners


def build_index(root: Path, manifest: dict) -> dict:
    owners = validate_manifest(manifest)
    entries = []
    by_path: dict[str, list[str]] = {}
    for owner in owners:
        owned = []
        for path in owner["owned"]:
            rel = str(_safe_rel(path))
            by_path.setdefault(rel, []).append(owner["agent"])
            owned.append({
                "path": rel,
                "present": (root / rel).exists(),
            })
        entries.append({
            "agent": owner["agent"],
            "wave": owner["wave"],
            "role": owner["role"],
            "task": owner["task"],
            "source": owner["source"],
            "supersedes": list(owner.get("supersedes", [])),
            "notes": owner.get("notes", ""),
            "owned": owned,
        })

    conflicts: list[dict] = []
    for path in sorted(by_path):
        claimants = by_path[path]
        if len(claimants) > 1:
            conflicts.append({
                "kind": "duplicate_path",
                "path": path,
                "owners": claimants,
            })

    active = {entry["agent"] for entry in entries}
    history = {
        record["agent"]: record for record in manifest.get("superseded", [])
    }
    successions = []
    for entry in entries:
        for old in entry["supersedes"]:
            stale = old in active
            record = {
                "successor": entry["agent"],
                "superseded": old,
                "stale": stale,
            }
            provenance = history.get(old)
            if provenance is not None:
                # Old terminal task id preserved verbatim as provenance.
                record["superseded_task"] = provenance["task"]
                record["superseded_source"] = provenance["source"]
            successions.append(record)
            if stale:
                conflicts.append({
                    "kind": "stale_successor",
                    "superseded": old,
                    "successor": entry["agent"],
                    "detail": "superseded agent is still an active owner in this manifest",
                })
    conflicts.sort(key=lambda c: (c["kind"], str(c.get("path", c.get("superseded", "")))))

    total_paths = sum(len(entry["owned"]) for entry in entries)
    present = sum(1 for entry in entries for p in entry["owned"] if p["present"])
    return {
        "schema": SCHEMA,
        "tool": TOOL,
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "repo_root": str(root),
        "selection": (
            "explicit manifest only; docs prose, status/outbox files, READY "
            "markers, mtimes and file presence never imply ownership or liveness"
        ),
        "owners": entries,
        "successions": successions,
        "superseded_history": [
            {
                "agent": record["agent"],
                "task": record["task"],
                "source": record["source"],
                "superseded_by": record["superseded_by"],
            }
            for record in manifest.get("superseded", [])
        ],
        "conflicts": conflicts,
        "summary": {
            "owners": len(entries),
            "owned_paths": total_paths,
            "paths_present": present,
            "paths_absent": total_paths - present,
            "successions": len(successions),
            "superseded_records": len(history),
            "conflicts": len(conflicts),
        },
        "ok": not conflicts,
        "limits": [
            "an agent absent from the manifest is simply not indexed; that is not a claim that its paths are unowned or abandoned",
            "absent owned paths are not conflicts: wave workers create their files during their task",
            "successions are recorded exactly as manifest 'supersedes' lists state them; nothing is inferred",
            "superseded history preserves old verbatim task ids as provenance; it never makes a predecessor active",
            "presence is one stat per explicitly listed path; the tool never scans the tree",
        ],
    }


def default_out_path() -> Path:
    stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
    rand = "".join(random.choice(string.ascii_lowercase + string.digits) for _ in range(6))
    return DEFAULT_OUT_PARENT / f"{stamp}-{rand}" / "index.json"


def write_json(path: Path, payload: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as fh:
        json.dump(payload, fh, indent=2, sort_keys=False)
        fh.write("\n")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Explicit fleet ownership index: validates an explicit owner/path manifest, detects exact duplicate claims and stale handoffs (read-only, private JSON out).",
    )
    parser.add_argument("--manifest", type=Path, default=None,
                        help="explicit JSON input roster (default: embedded wave-34/35 roster)")
    parser.add_argument("--out", type=Path, default=None,
                        help="exact output JSON path (default: unique run dir under build/w35-owner-refresh/)")
    parser.add_argument("--stdout", action="store_true", help="print JSON instead of writing any file")
    parser.add_argument("--check", action="store_true",
                        help="exit 0 iff the manifest has no duplicate-path or stale-successor conflicts; exit 3 otherwise")
    parser.add_argument("--print-manifest", action="store_true", help="dump the embedded roster and exit")
    parser.add_argument("--repo-root", type=Path, default=Path("."), help="repository root (default: cwd)")
    args = parser.parse_args(argv)

    root = args.repo_root.resolve()
    if args.print_manifest:
        json.dump(DEFAULT_MANIFEST, sys.stdout, indent=2)
        sys.stdout.write("\n")
        return 0

    if args.manifest is None:
        manifest = DEFAULT_MANIFEST
    else:
        try:
            with args.manifest.open("r", encoding="utf-8") as fh:
                manifest = json.load(fh)
        except (OSError, ValueError) as exc:
            print(f"ERROR: cannot read manifest {args.manifest}: {exc}", file=sys.stderr)
            return 2

    try:
        payload = build_index(root, manifest)
    except ManifestError as exc:
        print(f"ERROR: invalid manifest: {exc}", file=sys.stderr)
        return 2

    text = json.dumps(payload, indent=2) + "\n"
    if args.stdout:
        sys.stdout.write(text)
    else:
        out = args.out if args.out is not None else default_out_path()
        out = out if out.is_absolute() else root / out
        write_json(out, payload)
        print(f"ownership index: {payload['summary']['owners']} owners, "
              f"{payload['summary']['owned_paths']} paths, "
              f"{payload['summary']['superseded_records']} superseded records"
              f" -> {out}")
        for entry in payload["owners"]:
            print(f"  w{entry['wave']}  {entry['agent']:<28} {entry['role']}")
    for conflict in payload["conflicts"]:
        if conflict["kind"] == "duplicate_path":
            print(f"  CONFLICT duplicate_path {conflict['path']}: {', '.join(conflict['owners'])}",
                  file=sys.stderr)
        else:
            print(f"  CONFLICT stale_successor {conflict['superseded']} "
                  f"-> {conflict['successor']}", file=sys.stderr)

    if args.check:
        if payload["conflicts"]:
            print(f"CHECK: {len(payload['conflicts'])} conflict(s)", file=sys.stderr)
            return 3
        print("CHECK: no duplicate claims, no stale successors", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
