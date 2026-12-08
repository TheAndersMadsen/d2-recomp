# w34-acceptance-snapshot — status

Updated: 2026-10-07T20:15 local (GLM Flash)

## Current task

Successor of terminal w32-acceptance-refresh. Replaced the old
`aggregate-103-2` selection as the current aggregate with the
explicitly root-verified wave-29 freeze
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(117 PASS / 0 FAIL / 4 INCOMPLETE, 121 rows), keeping the wave-25 record
as an explicitly HISTORICAL entry. Recorded claim hashes are never
rehashed against live files to clear drift.

## Verified results (exact commands below)

- New entry `aggregate-117-4`: recounted `results.json` live — 121 rows =
  117 PASS / 0 FAIL / 4 INCOMPLETE; 105 shared lanes with **0 status
  changes** vs the wave-25 baseline + **16 new rows** (14 PASS + 2
  structural INCOMPLETE: `test-save-header` ×2 skipped=3 inherited,
  `test-d2s-bundle` ×2 skipped=2 by design). Counts anchored via a
  manifest `facts` check; source anchors transcribed from the freeze's own
  `source-sha256.json`.
- `input-fix-edge` flipped `pending` → `integrated` **only** because the
  full 2,091-check regression is now anchored to actual freeze rows:
  `test-game-input-path{,-sanitize}` PASS ×4, both plain lane logs read
  `game_input_path_test: 2091 checks, 0 failures (all contracts)`.
  Entry status is now `frozen`.
- Cine/audio remain `pending` (cine additionally `current_drift`, audio
  `pending_integration`): neither focused fixture has a lane in the freeze's
  121 rows, so they wait for root-accepted future lane evidence — READY
  text never flips them.
- Honest drift at index time (recorded hashes kept, never rehashed):
  - `aggregate-117-4`: live `Makefile` `a7a2b426…` and
    `tools/check_all.sh` `22861633…` differ from the freeze's recorded
    `e58a3d90…` / `c41292e2…` (roster extension recorded by privatebuild,
    then further build-rules edits at ~22:04 by w34-buildmedialanes) →
    `current_drift` while its row-count fact stays `match`.
  - `aggregate-103-2` (HISTORICAL): both claims still drift, by design.
  - `cine-rate-exact`: live `platform/host/cine_binding.{c,h}` drifted from
    the root-verified `verify-4bugrgdp` hashes → `current_drift`.

READY TO COMMIT — files:

- `tools/fleet_acceptance_index.py` (selection + output parent + provenance)
- `tests/astra_wave29/test_fleet_acceptance_index.py` (8-entry selection,
  new-aggregate bounds, input integration, live-status checks)
- `docs/fleet/ACCEPTANCE_INDEX.md` (rewritten for the wave-29 freeze)
- `docs/fleet/status/w34-acceptance-snapshot.md` (this file)
- `docs/fleet/outbox/w34-acceptance-snapshot.md` (FYI to build-rules owner)

Private run output (gitignored): `build/w34-acceptance-snapshot/acceptance-index/20261007T200957Z-wbzisv/index.json`

## Verify commands

```sh
python3 tests/astra_wave29/test_fleet_acceptance_index.py
#   -> Ran 30 tests ... OK
python3 tools/fleet_acceptance_index.py --repo-root .
#   -> 8 entries; frozen 4 / current_drift 3 / missing_private 0 /
#      pending_integration 1 (statuses as listed in ACCEPTANCE_INDEX.md)
python3 tools/repo_guard.py tree
#   -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
nice -n 10 python3 - <<'EOF'   # independent recount of the freeze rows
import json; from collections import Counter
rows = json.load(open('build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/results.json'))['results']
print(len(rows), Counter(r['status'] for r in rows))
#   -> 121 Counter({'PASS': 117, 'INCOMPLETE': 4})
EOF
```

## Limits / non-claims

- The index makes no boot/canonical, registry-reload, Apple CMake identity,
  decoder-bridge or playback claims; w31-town-exit, w26-registry-reload,
  w28-identity-repair and w31-cine-bridge retain those lanes.
- Build rules keep drifting between freezes; aggregate entries will
  honestly show `current_drift` until the next root-observed freeze.
- `--check` exits 3 by design (not every entry is frozen; frozen-ness is
  not the goal — honesty is).
