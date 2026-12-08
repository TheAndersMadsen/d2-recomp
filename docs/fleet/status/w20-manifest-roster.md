# w20-manifest-roster — status

Updated: 2026-10-07 ~21:40 CEST. Agent: w20-manifest-roster (glm-5.3-flash).
Owned: `tools/fleet_package_manifest.py`, `tests/test_fleet_package_manifest.py`,
`docs/fleet/PACKAGES.json` + these two fleet files; ignored scratch under
`build/w20-manifest-roster/` (verification log only).

## Current task

Fix the completed w17 manifest generator's hardcoded wave-18 ownership —
**DONE**. The generator no longer embeds any roster: `ROSTER_SOURCE`,
`ROSTER_NOTE` and the hardcoded wave-18 `ROSTER` dict are gone. Ownership now
comes only from an explicit machine-readable snapshot input
(`--roster PATH`, default `build/fleet-wave20/roster.json` when present and
usable). The tool reads no roster prose (`docs/FLEET_WAVE*.md` are not
inputs) and never infers live status from READY text or document recency.

## What changed

- `tools/fleet_package_manifest.py` (schema bumped `fleet-packages/1` -> `/2`):
  - Snapshot loader accepts the orchestrator format (`tasks[].name/.owned`
    verbatim comma lists, `prior[]` names normalised e.g.
    `wave17-20261007-w17-package-manifest-r1` -> `w17-package-manifest`, no
    paths enumerated for prior lanes), a pre-annotated `{"wave","owners"}`
    form, or a plain owner mapping. Snapshot file bytes are SHA-256-recorded
    in the manifest (`roster.snapshot_sha256`) for provenance.
  - Tolerant on live snapshots: tasks without usable `owned` paths (e.g.
    `w20-build-finish`, `w20-world-state2` right now) are recorded under
    `roster.ignored_tasks`, never guessed; hard error only if nothing is
    usable or an explicitly given `--roster` is unreadable.
  - Staging-block contract: every entry carries `ownership`
    (`snapshot-active` / `snapshot-ambiguous` / `unowned`), and
    `staging_blocked` + `staging_block_reasons` for unknown ownership,
    ambiguous snapshot matches, superseded claims (claimant differs from the
    snapshot owner, including `inherited_from` chains), claimants marked
    completed in the snapshot prior list, and multi-claimant READY overlap.
    The manifest is explicitly not a staging instruction; the tool performs
    no git writes (only read-only `git rev-parse HEAD`) — enforced by a
    subprocess-guard test.
  - `--require-wave N`: hard error (exit 2) when the snapshot declares no
    wave or an older one — the outdated-snapshot recurrence of the original
    bug is a hard failure, not a silent marking.
  - Hashes, missing/overlap warnings, READY parser rules, self-entry,
    determinism (sorted keys, no mtimes) all preserved unchanged.
- `tests/test_fleet_package_manifest.py`: all 22 original tests kept (same
  names), 17 added = 39 total. New regressions: outdated wave (API+CLI),
  missing wave under `--require-wave`, inherited active owner blocks the
  prior owner's claim, terminal successor takes only ceeded paths while the
  completed-retained owner keeps the rest, completed-prior claimant blocked,
  ambiguous snapshot ownership blocked, unknown ownership blocked,
  snapshotless run blocks everything, no ownership inference from
  READY/prose, default-snapshot autoload + provenance recording, unusable
  default warns and continues, tolerant `ignored_tasks`, all-pathless
  snapshot unusable, tool-never-stages subprocess guard.
- `docs/fleet/PACKAGES.json`: regenerated from the live tree with
  `roster.source = build/fleet-wave20/roster.json`.

No older roster doc was modified; `docs/fleet/INTEGRATION_QUEUE.md` stays
untouched and no queue verdicts are re-encoded (no historical duplication).

## Last verified results (my measurements this session)

```
$ python3 tests/test_fleet_package_manifest.py
Ran 39 tests in 0.545s
OK                                          # 22 original + 17 new

$ python3 tools/fleet_package_manifest.py
wrote docs/fleet/PACKAGES.json: 90 packages, 570 files hashed, 0 missing,
79 overlap warnings, 17 active-owner marked, 455 staging-blocked paths

$ python3 tools/fleet_package_manifest.py --check
CHECK PASS: docs/fleet/PACKAGES.json matches live tree (90 packages,
570 files hashed, 0 missing, 79 overlap, 17 active-owner marked,
455 staging-blocked paths)

$ python3 tools/fleet_package_manifest.py --require-wave 20 ; echo rc=$?
SNAPSHOT ERROR: snapshot declares no wave (required 20)
rc=2                                        # root's roster.json has no wave field

$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Snapshot picked up live (roster block of the shipped manifest):
`source=build/fleet-wave20/roster.json`, `wave=null`,
`snapshot_sha256=f752cc99e66ec859…`, owners = the six wave-20 lanes with
explicit paths (`w20-save-strict`, `w20-table-compat`,
`w20-seh-activation`, `w20-manifest-roster`,
`w20-save-integration-check`, `w20-progress-images`);
`ignored_tasks=[w20-build-finish, w20-world-state2]` (pathless in the
snapshot); `prior` lists the 11 completed/running wave17–19 task names.

Live-tree signals working as designed (snapshot at generation time):
- 13 superseded claims, e.g. old w12-saves READY on `docs/reversing/D2S.md`
  (snapshot owner `w20-save-strict`), old w17-save-db READY on
  `docs/reversing/D2S_ITEMDB.md` (owner `w20-table-compat`), and the
  completed w17-package-manifest READY on my three package files.
- 455 of 458 staging-relevant paths are staging-blocked, mostly
  ownership-unknown: the snapshot enumerates only wave-20 lanes, so every
  retained wave12–19 path is explicitly blocked pending root's snapshot
  extension. 3 paths unblocked (a wave-20 lane's own exclusive claims).
- Counts move with the live tree (peers are active); `--check` is the
  freshness gate, per-entry flags are the content.

## Honest limitations

- The tool proves byte presence and ownership coverage only. PASS evidence
  in peer statuses remains the owners' own claims; nothing here accepts or
  stages.
- Snapshot coverage is partial by design: wave18/19 retained owners and the
  two pathless wave-20 lanes are not enumerated in the current
  `build/fleet-wave20/roster.json`, so their paths read as unowned/blocked.
  This is the requested fail-closed behaviour, not lost information.
- The snapshot declares no wave field, so `--require-wave` cannot be used
  against it yet (see outbox proposal to root).
- `roster.snapshot_sha256` means any root edit to `build/fleet-wave20/
  roster.json` after my generation flips `--check` to FAIL — same drift
  signal as any other live file; regenerate then.

## READY TO COMMIT — exact file list

- tools/fleet_package_manifest.py
- tests/test_fleet_package_manifest.py
- docs/fleet/PACKAGES.json
- docs/fleet/status/w20-manifest-roster.md
- docs/fleet/outbox/w20-manifest-roster.md

Verify commands for root (re-run; ~2 s, no builds, no git writes):

```
python3 tests/test_fleet_package_manifest.py    # expect: OK (39 tests)
python3 tools/fleet_package_manifest.py --check # expect: CHECK PASS, or FAIL
    # FAIL means the tree or the snapshot moved after my generation:
    # regenerate (python3 tools/fleet_package_manifest.py), diff the new
    # warnings/roster against the committed ones, review, then decide.
python3 tools/repo_guard.py tree                # expect: clean, 0 violations
python3 -c "import json;d=json.load(open('docs/fleet/PACKAGES.json'));print(d['schema'],d['roster']['source'],d['roster']['wave'])"
    # expect: fleet-packages/2 build/fleet-wave20/roster.json None
```

## NEXT

Root: extend `build/fleet-wave20/roster.json` with explicit `owned` paths
for the retained wave18/19 owners (and the two pathless w20 lanes) plus a
`"wave": 20` field; the manifest then marks those paths and `--require-wave
20` becomes usable. Until then, treat every `staging_blocked` entry with an
`ownership-unknown` reason as "consult the owner's status doc directly".
