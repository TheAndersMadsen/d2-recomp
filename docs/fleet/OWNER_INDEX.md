# Fleet ownership index

Small explicit-manifest index of **who owns which path right now**, so
agents stop colliding on shared private-build status files and stop
acting on stale owner handoffs. Implemented by
`tools/fleet_owner_index.py` (stdlib, read-only over the repo, private
JSON output); self-test `tests/astra_wave33/test_fleet_owner_index.py`.
Owner: `w35-owner-refresh` (see `docs/fleet/status/w35-owner-refresh.md`).
Refreshed 2026-10-07 for the root wave-34/35 rosters and the
w33-combat boot succession; successor terminal of `w33-ownership-index`
(25 tests), now 38 tests.

## Honesty contract

- **The manifest is the only truth.** Liveness is never inferred from
  `docs/fleet/` prose, status/outbox files, `READY TO COMMIT` markers,
  mtimes or file presence. An agent is indexed exactly when the
  manifest lists it.
- **Supersession is explicit only.** A predecessor is reported as
  superseded exactly when a successor's `supersedes` list names it. No
  guessing from wave numbers, names, dates or absence.
- **Old task ids are provenance, never resurrection.** The optional
  `superseded` manifest section preserves each terminal owner's
  verbatim delegated-task id and roster source. A history record may
  not name an active owner, its `superseded_by` must be an active
  owner that explicitly lists the same agent in `supersedes`, and a
  history record never makes a predecessor active again.
- **Stale handoffs are a conflict.** If a `supersedes` name is *still*
  an active owner in the manifest, the handoff never completed and is
  reported as `stale_successor` (`--check` exits 3).
- **Exact duplicate claims are a conflict.** The same owned path listed
  by two owners is reported as `duplicate_path` with every claimant
  (`--check` exits 3).
- **Presence is informational, never liveness.** An owned path missing
  from the tree is not a conflict: wave workers create files during
  their task (at refresh time the wave-35 outputs were still being
  written by root). Presence of a file does not make anyone an owner.
- **Read-only.** One `stat()` per listed path; the only file ever
  written is the output JSON under `build/w35-owner-refresh/`
  (gitignored) — or nothing at all with `--stdout`. No subprocesses,
  builds, network, polling or agent actions.

## Snapshot vs actually-active

The index answers **ownership**, one point-in-time manifest snapshot;
it never answers **who is running right now**. Keep the two apart:

- *Manifest snapshot* (below): transcribed from the root rosters
  `docs/FLEET_WAVE34.md` and `docs/FLEET_WAVE35.md`, the owners their
  headers name as retained (`w33-combat-observation` boot/canonical,
  `w33-runtime-prepare` new module) and `w31-headers-next` named by the
  wave-35 brief. Roster owners are indexed even while their outputs are
  still unwritten; that is presence, not liveness.
- *Actually-active key owners* (wave-35 orchestrator brief,
  2026-10-07): `w33-combat-observation` sole boot, `w33-runtime-prepare`
  `game_runtime` new module, `w34-audio-contracts` production metadata,
  `w34-cine-playback-adapter` cine binding, `w34-build-media-lanes`
  Makefile/check_all, `w34-acceptance-snapshot` acceptance index,
  `w34-gallery-bloodmoor` gallery, `w31-headers-next` header checker,
  `w34-commit-closure-check` packaging closure check — plus the wave-35
  roster workers launched alongside this refresh. Running status is
  root's knowledge; this index records none of it.

## Usage

```sh
python3 tools/fleet_owner_index.py --check          # 0 = no conflicts (private JSON written)
python3 tools/fleet_owner_index.py --stdout         # print index, write nothing
python3 tools/fleet_owner_index.py --manifest PATH  # explicit JSON input roster
python3 tools/fleet_owner_index.py --out PATH       # exact private output path
python3 tools/fleet_owner_index.py --print-manifest # dump the embedded roster
```

A roster entry carries: `agent`, `wave`, `role`, `owned` (unique safe
relative paths), `task` (verbatim delegated-task id), `source` (the root
roster it was transcribed from), optional `supersedes` (explicit names
only) and `notes`. A `superseded` history record carries: `agent`,
`task` (old verbatim id, preserved), `source`, `superseded_by`.

## Current roster (2026-10-07, embedded in the tool)

15 owners / 42 owned paths, no duplicate claims, no stale successors.

| Agent | Role | Owned paths |
|---|---|---|
| w35-thread-membership | guest thread membership (winshim production) | runtime/src/winshim.c, runtime/include/d2r/winshim.h, tests/astra_wave35/thread_membership_test.c, docs/fleet/THREAD_MEMBERSHIP.md |
| w35-exit-boundary-design | exit boundary review (read-only production) | docs/fleet/PROCESS_EXIT_BOUNDARY.md, tests/astra_wave35/exit_callback_lock_test.c |
| w35-owner-refresh | ownership index | tools/fleet_owner_index.py, tests/astra_wave33/test_fleet_owner_index.py, docs/fleet/OWNER_INDEX.md |
| w35-ci-media-preflight | CI media lanes preflight | .github/workflows/ci.yml, tests/astra_wave35/test_ci_media_lanes.py, docs/fleet/CI_MEDIA_LANES.md |
| w35-source-only-smoke | source-only smoke recipe | tests/astra_wave35/test_source_only_smoke.py, docs/fleet/SOURCE_ONLY_SMOKE.md |
| w34-audio-contracts | DSOUND production contract metadata | metadata/win32-import-contracts.json, tests/astra_wave34/test_dsound_contracts.py, docs/fleet/DSOUND_CONTRACT_ACTIVATION.md |
| w34-cine-playback-adapter | cine playback binding | platform/host/cine_binding.c/.h, tests/astra_wave34/cine_playback_binding_test.c, docs/fleet/CINE_PLAYBACK_BINDING.md |
| w34-guest-thread-lifetime | guest thread lifetime review | docs/fleet/GUEST_THREAD_LIFETIME.md, tests/astra_wave34/guest_thread_lifetime_test.c |
| w34-build-media-lanes | build rules (sole) | Makefile, tools/check_all.sh, docs/BUILD.md, docs/fleet/FLEET_STATUS.md |
| w34-acceptance-snapshot | acceptance index | tools/fleet_acceptance_index.py, tests/astra_wave29/test_fleet_acceptance_index.py, docs/fleet/ACCEPTANCE_INDEX.md |
| w34-gallery-bloodmoor | progress gallery | tools/fleet_progress_gallery.py, tests/test_fleet_progress_gallery.py, docs/fleet/PROGRESS_IMAGES.md |
| w34-commit-closure-check | packaging closure check | tests/astra_wave34/test_packaging_closure.py, docs/fleet/PACKAGING_CLOSURE_CHECK.md |
| w33-combat-observation | boot/canonical (sole) | build/game/libgame114b.a |
| w33-runtime-prepare | runtime prepare module (new module only; NOT boot) | platform/host/game_runtime.c/.h, tests/astra_wave33/game_runtime_prepare_test.c, docs/fleet/GAME_RUNTIME_PREPARE.md |
| w31-headers-next | public header checker | tests/astra_wave21/public_header_verify.py, docs/fleet/PUBLIC_HEADER_VERIFICATION.md |

Explicit successions (roster sentences only; superseded agents are not
active owners, so no `stale_successor` conflicts). Old verbatim task
ids are preserved in the tool's `superseded` section and echoed into
every index run as `superseded_task`/`superseded_source`:

| Successor | Superseded (terminal) | Roster sentence | Preserved old task id (suffix) |
|---|---|---|---|
| w33-combat-observation | w32-bridge-exit | FLEET_WAVE33: "Sole boot/canonical successor to completed w32-bridge-exit" | `wave32-20261007-w32-bridge-exit-r1` |
| w34-build-media-lanes | w32-build-finish | FLEET_WAVE34: "Succeed completedw32buildfinish as solebuildrules owner" | `wave32-20261007-w32-build-finish-r1` |
| w34-acceptance-snapshot | w32-acceptance-refresh | FLEET_WAVE34: "Successor terminalw32refresh" | `wave32-20261007-w32-acceptance-refresh-r1` |
| w34-gallery-bloodmoor | w32-gallery-current | FLEET_WAVE34: "Successor terminalw32gallery42tests71captures" | `wave32-20261007-w32-gallery-current-r1` |
| w35-owner-refresh | w33-ownership-index | FLEET_WAVE35: "Successor terminalw33ownership25tests" | `wave33-20261007-w33-ownership-index-r1` |
| w35-ci-media-preflight | w28-ci-next | FLEET_WAVE35: "Succeed completedw28 CIowner" (w28 CI owner, per FLEET_WAVE28) | `wave28-20261007-w28-ci-next-r1` |

All preserved ids carry the wave-28/32/33 delegated-task prefix
(`command%3Amcp%3A76b5e0cd-…%3Adelegate-task%3A…`); wave-34/35 roster
entries use the current prefix
(`command%3Amcp%3Ac428b63a-…%3Adelegate-task%3A…`). Both are kept
verbatim — the tool stores them as
`_TASK_PREFIX_W31_33` / `_TASK_PREFIX_W34_35`.

## Scope limits

- Workers not in the wave-34/35 rosters, the retained-header names or
  the wave-35 brief are **not indexed** — for example
  `w32-cine-rate-integration`, `w32-apple-input-wiring`,
  `w33-apple-geometry`, `w33-audio-catalogue`, `w33-fixture-initial-fix`
  and `w33-cine-portable-recipe`. That is a statement about this
  snapshot, **not** a claim that their paths are unowned or abandoned.
  Extend the manifest (edit the embedded roster or pass `--manifest`)
  when root names them, never by inference.
- `w33-runtime-prepare` owns its pre-entry new module only and is NOT
  boot; sole boot/canonical is `w33-combat-observation`, which owns the
  shared-archive rebuild right (per `docs/fleet/README.md`) and no
  tracked production source. Sole build rules are
  `w34-build-media-lanes`, including the aggregate under
  `build/privatebuild/aggregate/` — nobody else re-aggregates.
  `w35-exit-boundary-design` is production read-only;
  `w35-thread-membership` owns winshim production.
- Status/outbox per agent remain the only cross-agent channels; this
  index never replaces them and never rewrites another agent's files.
