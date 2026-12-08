# w35-owner-refresh — status

Task: refresh the explicit ownership manifest for the root wave-34/35
rosters and the w33-combat boot succession (successor terminal
`w33-ownership-index`, 25 tests). Owned:
`tools/fleet_owner_index.py`, `tests/astra_wave33/test_fleet_owner_index.py`,
`docs/fleet/OWNER_INDEX.md`.

## What changed

- Embedded roster refreshed: wave-35 (5 workers), wave-34 (7 workers),
  retained `w33-combat-observation` (sole boot/canonical, supersedes
  `w32-bridge-exit`) and `w33-runtime-prepare` (new module only) per the
  wave-34/35 headers, plus `w31-headers-next` per the wave-35 brief.
  15 owners / 42 owned paths, no duplicate claims.
- Outdated claims fixed: sole boot is `w33-combat-observation` (not
  `w32-bridge-exit`); sole build rules are `w34-build-media-lanes` (not
  `w32-build-finish`).
- New explicit `superseded` manifest section preserves the six terminal
  owners' verbatim old delegated-task ids + roster sources as
  provenance (`w32-bridge-exit`, `w32-build-finish`,
  `w32-acceptance-refresh`, `w32-gallery-current`, `w33-ownership-index`,
  `w28-ci-next`); successions echo `superseded_task`/`superseded_source`.
  Strict validation: a history record may not name an active owner, and
  `superseded_by` must be an active owner listing the agent in its
  `supersedes`.
- Two verbatim task-id prefixes kept exact: wave-28/32/33 rosters use
  the `76b5e0cd-…` delegated-task instance, wave-34/35 use `c428b63a-…`.
- Default private output moved to `build/w35-owner-refresh/owner-index/`
  (unique per-run dirs, gitignored).
- Docs: `OWNER_INDEX.md` now separates the manifest snapshot from the
  wave-35 brief's actually-active key owners and lists non-indexed
  w32/33 workers as "not indexed ≠ abandoned".
- Tests: 25 → 38 (new: superseded-history validation round-trip and 6
  rejection cases, latest-handoff claims, wave-35 ownerships without
  duplicates, per-wave task-id prefix, provenance preservation,
  snapshot-vs-liveness).

## Last verified (2026-10-07)

- `python3 -m py_compile tools/fleet_owner_index.py
  tests/astra_wave33/test_fleet_owner_index.py` → OK
- `python3 tools/fleet_owner_index.py --check` → exit 0,
  `CHECK: no duplicate claims, no stale successors`;
  `ownership index: 15 owners, 42 paths, 6 superseded records ->
  build/w35-owner-refresh/owner-index/20261007T202131Z-cz5i2i/index.json`
- `python3 tests/astra_wave33/test_fleet_owner_index.py` → Ran 38 tests, OK
- `python3 tools/repo_guard.py tree` → clean, 0 violations

No aggregate/full rebuild run (per brief: no global aggregate while
other work is active); these changes are Python/docs only and do not
enter any C linkset.

## READY TO COMMIT (root alone)

Files (exactly these five; three owned + two of mine):

- `tools/fleet_owner_index.py`
- `tests/astra_wave33/test_fleet_owner_index.py`
- `docs/fleet/OWNER_INDEX.md`
- `docs/fleet/status/w35-owner-refresh.md`
- `docs/fleet/outbox/w35-owner-refresh.md`

sha256 (refresh-time):
- tools/fleet_owner_index.py
  4d0a3db43742abe99a6bda4348992b8ea34e83dfe8fae6038d8ec687caac32db
- tests/astra_wave33/test_fleet_owner_index.py
  355406cfdc5c10d366159ff8e1989b10751a2cd90cddf4e1a975b567868355ed
- docs/fleet/OWNER_INDEX.md
  a7ffd6d3ea6ebffd228df59979522aa3860b7deae58f530bba39d804b901e02b

Verify commands for root:

```sh
python3 tools/fleet_owner_index.py --check
python3 tests/astra_wave33/test_fleet_owner_index.py
python3 tools/repo_guard.py tree
```
