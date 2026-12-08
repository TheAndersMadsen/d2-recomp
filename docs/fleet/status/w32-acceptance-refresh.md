# w32-acceptance-refresh

STATUS: done. Successor terminal acceptance index (7 entries): added
root-verified wave-31 `cine-rate-exact` (verify-4bugrgdp) and
`audio-async-lifecycle` (run-araid1ng) entries; preserved the existing
honest flags — `aggregate-103-2` stays **current_drift** (live `Makefile`
`e58a3d90…`, `tools/check_all.sh` `c41292e2…` vs recorded `f2a000d5…` /
`ef75f7fd…`, w29-build-register owns both) and `input-fix-edge` stays
**pending_integration**. Nothing was flipped by READY text; both new
entries are recorded `pending` because neither test is referenced by
Makefile/check_all.sh and lane registration belongs to w29-build-register.

## READY TO COMMIT

- tools/fleet_acceptance_index.py
- tests/astra_wave29/test_fleet_acceptance_index.py
- docs/fleet/ACCEPTANCE_INDEX.md
- docs/fleet/status/w32-acceptance-refresh.md

Verify (repository root):

```sh
python3 tests/astra_wave29/test_fleet_acceptance_index.py
python3 tools/fleet_acceptance_index.py
python3 tools/fleet_acceptance_index.py --check   # expected exit 3 (4 non-frozen entries)
python3 tools/repo_guard.py tree
```

Actual results 2026-10-07:

- Tests: `Ran 28 tests in 0.019s` / `OK` (incl. new
  `test_wave31_entries_are_bounded_and_explicitly_unintegrated`).
- Index run `20261007T194321Z-zvgtzo`, `git_head 80c922e5…`:
  frozen world-save-real-parse / memory-admission-review /
  bink-binding-review; pending_integration input-fix-edge /
  cine-rate-exact / audio-async-lifecycle; current_drift aggregate-103-2.
  Summary `{frozen: 3, current_drift: 1, missing_private: 0,
  pending_integration: 3}` — status counts only, no percentage.
- `--check` exit 3: `non-frozen entries: input-fix-edge, aggregate-103-2,
  cine-rate-exact, audio-async-lifecycle` (expected; honest).
- `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
- All 14 new wave-31 claim hashes verified live (`verdict: match`);
  all required evidence present under the two root-verified runs.
- Output is private JSON under
  `build/w32-acceptance-refresh/acceptance-index/<run>/index.json`.
- No C files touched, no compilers run, no aggregate/build-lane reruns
  (w29-build-register owns those); no git writes, installs, nested
  agents, schedules.

NEXT: if root accepts, w29-build-register may register the two focused
fixtures as aggregate lanes, after which a successor flips both entries'
`integration` to `integrated` with that owner's evidence — never from
READY text. If the build rules refreeze, re-record `aggregate-103-2`
claim hashes from the new frozen snapshot.
