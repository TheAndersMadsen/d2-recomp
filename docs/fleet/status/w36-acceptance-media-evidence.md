# w36-acceptance-media-evidence — status

Updated: 2026-10-07T20:26Z

## Current task

Successor of the completed w34-acceptance-snapshot (30 tests, 8 entries).
Incorporated root's focused registered-lane media build
(`make CC=gcc BUILD_DIR=build/root-media-verification-20261007
test-cine-rate test-audio-async`, 2026-10-07 22:09–22:10Z local,
successful; w34-build-media-lanes had already recorded GCC/Clang plain+san
runs of the same lanes, exit 0 ×8 in
`build/w34-build-media-lanes/20261007T200432Z-focused/`) into the
acceptance index **without misrepresenting it**: the run recorded no
immutable hash manifest, so it is availability-only evidence + dated
provenance, never a claim and never an integration.

## Decision recorded (integration label)

- The exact immutable manifest that could anchor an integration label
  **does not exist** for the root run (no `inputs.json` / `hashes.json` /
  `results.json` in `build/root-media-verification-20261007/` — only two
  derived binaries and the published `--skip-close` expected-fail log).
- The wave-29 freeze's 121 rows contain **no** `test-cine-rate` /
  `test-audio-async` row (recounted live from its `results.json`).
- Therefore both wave-31 entries keep `integration: pending` and no hash
  is invented for the root run. Lane registration (live `Makefile`
  `a7a2b426…` / `check_all.sh` `22861633…`) is provenance, not
  integration.

## Verified results (exact commands below)

- Tool + tests updated; index output parent moved to
  `build/w36-acceptance-media-evidence/acceptance-index/` (unique per-run
  dirs, private JSON only).
- `cine-rate-exact`: root-run binary added as `required: false` /
  `claimed: false` evidence (observed `25bb4010…`); the two
  `cine_binding.{c,h}` claims still honestly report `drift` (live
  `d3dc211b…`/`eee634bc…` vs recorded `50789a99…`/`343dc804…` —
  legitimate later binding work; recorded hashes kept, never overwritten
  to hide it). Status stays `current_drift`, integration stays `pending`.
- `audio-async-lifecycle`: root-run binary + negative-control log added as
  availability-only evidence (observed `16af00dc…` / `990235b8…`; log
  reads `FAIL line 125: atomic_load(&p->active) == 0`). All eight source
  claims still byte-match. Status stays `pending_integration`.
- `aggregate-117-4` untouched: recorded freeze-time hashes kept
  (`Makefile` `e58a3d90…`, `check_all.sh` `c41292e2…`) → honestly
  `current_drift` after the later build-rule edits; its 117/4 row-count
  fact stays `match`. No rehash anywhere.
- Summary unchanged vs w34: frozen 4 / current_drift 3 / missing_private
  0 / pending_integration 1 (8 entries). `--check` exits 3 by design.
- All seven report hashes re-verified byte-unchanged vs the w34 snapshot.

READY TO COMMIT — files:

- `tools/fleet_acceptance_index.py` (w36 manifest layer: root-run
  availability evidence + provenance, output parent, limits line)
- `tests/astra_wave29/test_fleet_acceptance_index.py` (31 tests; new
  root-run availability-only + never-integration test, bounds 9→11)
- `docs/fleet/ACCEPTANCE_INDEX.md` (w36 successorship, decision section,
  updated cine/audio bullets, usage/limits)
- `docs/fleet/status/w36-acceptance-media-evidence.md` (this file)
- `outbox/w36-acceptance-media-evidence.md` (FYI to w36-buildframe)

Private run output (gitignored):
`build/w36-acceptance-media-evidence/acceptance-index/20261007T202453Z-boai99/index.json`

## Verify commands

```sh
python3 tests/astra_wave29/test_fleet_acceptance_index.py
#   -> Ran 31 tests ... OK
python3 tools/fleet_acceptance_index.py --repo-root .
#   -> 8 entries; frozen 4 / current_drift 3 / missing_private 0 /
#      pending_integration 1 (cine + audio keep integration: pending)
python3 tools/fleet_acceptance_index.py --check --repo-root .
#   -> exit 3, "non-frozen entries: aggregate-117-4, aggregate-103-2,
#      cine-rate-exact, audio-async-lifecycle" (honesty by design)
python3 tools/repo_guard.py tree
#   -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
nice -n 10 python3 -c "import json; rows = json.load(open('build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/results.json'))['results']; lanes = {r['target'] for r in rows}; print(len(rows), 'test-cine-rate' in lanes, 'test-audio-async' in lanes)"
#   -> 121 False False   (freeze contains neither focused lane)
```

## Limits / non-claims

- No new gameplay acceptance, no autodetection, no percentage estimator:
  the selection is still exactly the eight manifest entries.
- Root's focused media-lane run is availability-only evidence; it never
  counts toward integration and no hash is anchored to it.
- No boot/canonical (w36-combat sole), build-rules (w36-buildframe sole),
  decoder-bridge (w31-cine-bridge), registry-reload (w26) or Apple CMake
  identity (w28) claims made or flipped.
- Recorded claim hashes are never rehashed against live bytes; drift
  stays visible.
