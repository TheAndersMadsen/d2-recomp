# w29-acceptance-index status

Task: build small stdlib read-only acceptance index of explicitly selected
completed acceptance reports (world/save, input fix, 103/2 aggregate, memory,
Bink) with claim-hash drift checks and private-evidence availability.

State: COMPLETE — all three owned deliverables in place, all checks green.

## Owned files (all complete)

- `tools/fleet_acceptance_index.py` — explicit-manifest acceptance index;
  private JSON output only; statuses frozen/current_drift/missing_private/
  pending_integration; no autodetection (accepted flag + root_context
  required); no percentage estimator; read-only over the repo.
- `tests/astra_wave29/test_fleet_acceptance_index.py` — 27 tests, synthetic
  tmp trees (stale/missing hashes, evidence availability, validation,
  no-autodetect, read-only/output, exit codes, live default-manifest shape).
- `docs/fleet/ACCEPTANCE_INDEX.md` — honesty contract, selection table,
  index-time report hashes, per-entry highlights, limits.

## Last verified results (2026-10-07T19:27Z)

- `nice -n 10 python3 tests/astra_wave29/test_fleet_acceptance_index.py`
  → `Ran 27 tests ... OK` (from repo root and from a foreign CWD).
- `nice -n 10 python3 tools/fleet_acceptance_index.py` → 5 entries:
  world-save-real-parse frozen; input-fix-edge pending_integration;
  aggregate-103-2 frozen; memory-admission-review frozen;
  bink-binding-review frozen. Run JSON:
  `build/w29-acceptance-index/acceptance-index/20261007T192724Z-wjw860/index.json`.
- aggregate recount from results.json: PASS=103, INCOMPLETE=2 (match).
- Drift demo (private manifest with corrupted hash + absent artifact):
  claim verdict `drift`, entry `missing_private` — detection works.
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `python3 tools/check_doc_links.py docs/fleet/ACCEPTANCE_INDEX.md` → OK.
- `make poc` / `make test` → pass (no C files touched by this task).

## Notes for root

- Live Makefile/check_all.sh still byte-match the frozen aggregate copies at
  index time; any edit by w29-build-register will correctly flip
  `aggregate-103-2` to current_drift on the next run — that is the intended
  stale-claim guard, not a regression.
- input-fix-edge is `pending_integration` because the 2,091-check input
  regression is not yet a shared lane; status auto-upgrades to frozen once
  the manifest's `integration` field flips (manifest edit, explicit only).

READY TO COMMIT

- tools/fleet_acceptance_index.py (new)
- tests/astra_wave29/test_fleet_acceptance_index.py (new)
- docs/fleet/ACCEPTANCE_INDEX.md (new)
- docs/fleet/status/w29-acceptance-index.md (new, this file)
- docs/fleet/outbox/w29-acceptance-index.md (new)

Verify:
```sh
python3 tests/astra_wave29/test_fleet_acceptance_index.py
python3 tools/fleet_acceptance_index.py --check || true   # exit 3 expected: input-fix pending
python3 tools/repo_guard.py tree
```
