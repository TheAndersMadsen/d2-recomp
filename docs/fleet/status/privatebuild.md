# privatebuild status (terminal w29-build-register; succeeded by w32-build-finish)

Current task: done — registered the five pending focused lanes with exact
owner-published link sets, proved each lane per compiler before any
aggregate, then froze and completed exactly ONE aggregate against the
explicit wave-25 baseline. The run finished normally (no duplicate, no
premature exit while the process ran) and is the run FLEET_WAVE32 directs
w32-build-finish to collect. This is my terminal report; the build-rules
ownership and this dashboard pass to w32-build-finish per FLEET_WAVE32.

## Final result (exact)

**117 PASS / 0 FAIL / 4 INCOMPLETE** over 121 rows (59 default targets ×
gcc+clang + apple-core ×2 + repo-guard), runner exit 1 = exactly the four
INCOMPLETE rows, all structural private-fixture skips, exit 0 each:

- `test-save-header` ×2, `OK (skipped=3)` — inherited wave-25 structural
  skip (authored game-byte `FleetHero.d2s` fixture never copied).
- `test-d2s-bundle` ×2, `Ran 29 tests … OK (skipped=2)` — NEW structural
  skip: the two `RealBundleTests` cases need the private tree, which is
  never copied into a frozen snapshot. Preserved as INCOMPLETE by design,
  never PASS (root's explicit instruction).

Run: `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/`;
baseline `build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4`;
duration 19:33:07Z → 19:44:09Z (≈11.0 min); nice-10, compilers sequential,
`-j3`, cmake from the pre-installed tools-venv PATH. Drift vs baseline:
sources 1053 unchanged / 28 changed / 156 added / 0 removed; fixtures
3/0/0/0. apple-core ×2 PASS (1.67s gcc / 1.57s clang; w28-identity-repair
completed per FLEET_WAVE32); repo-guard clean.

## New lanes (all registered in Makefile before the freeze)

| lane | link set (exact owner-published) | frozen rows | owner attribution |
|---|---|---|---|
| `test-d2s-initial{,-sanitize}` | d2s_initial_test.c + d2s_initial.c + d2s.c, `-Iruntime/include`, -O1 | PASS ×4 (5897 checks, 0 failures) | w24-initial-save |
| `test-save-itemdb` | save_itemdb_verify.py --cc \<cc\> (self-freezing driver, 119/139/139/199 contract) | PASS ×2 (VERIFY: PASS) | w20-save-integration-check |
| `test-d2s-bundle` | PYTHONDONTWRITEBYTECODE=1 python3 tests/test_d2s_bundle.py | INCOMPLETE ×2 (skipped=2, structural) | w23-bundle-guard |
| `test-dispatch-integration{,-sanitize}` | dispatch_integration_test.c + address_space/cpu/dispatch/pe_image/winshim.c + game_session.c, `-Iruntime/include -Iplatform/host -pthread -lm`, -O1 | PASS ×4 (sessions=3, 27 transfers, 12 shim calls) | w25-dispatch-check |
| `test-game-input-path{,-sanitize}` | game_input_path_test.c + user32_host_input.c + sdl_input.c + user32shim.c + address_space.c, `-Iruntime/include -Iplatform/host`, pkg-config sdl3, -pthread (FULL, not --core) | PASS ×4 (2091 checks, 0 failures) | w28-input-fix |

Focused proof BEFORE the freeze, one nice-10 compiler at a time, unique
outputs: `build/privatebuild/focused/20261010/07/26T193122Z-5448/`
(focused.log + per-lane BUILD_DIRs; gcc then clang; plain + ASan/UBSan
per C lane; both compilers for the python lanes). Dispatch negative
removal control proven once (gcc): compile exit=0, run exit=1,
`FAIL line 99: traps == (pop < 0 ? 1u : 0u)` — fails before release,
focused-only, never an aggregate lane.

check_all.sh: roster parsing extended to FLEET_WAVE26–29 (newest wave
wins) + representatives for the five new lanes. Registration audit after
the edits: `RESULT 12 candidate(s), 0 gap(s)` (both curated MANUAL_ONLY
rows now REGISTERED). CI lane-contract test: 16 tests OK, unchanged; no
CI file touched; no new target referenced by ci.yml.

## FILES (exact, all complete and green)

- `Makefile` — eight new targets (+ .PHONY, source/header vars), documented.
- `tools/check_all.sh` — waves 26–29 roster parsing + five representatives.
- `docs/BUILD.md` — wave-24/25/26/28 registration section, bundle-guard
  INCOMPLETE semantics, session-lane decision, audit state.
- `docs/fleet/FLEET_STATUS.md` — wave-29 snapshot section + succession record.
- `docs/fleet/status/privatebuild.md`, `docs/fleet/outbox/privatebuild.md`.
- Note: live `tools/check_all.sh` drifted AFTER the freeze (only change:
  roster lists gained FLEET_WAVE30/31/32, made ~21:43 local during the
  run — succession preparation, preserved, not reverted). The frozen copy
  + frozen Makefile prove my exact registered state; the live tree is not
  claimed aggregate-green.

## VERIFY (exact commands + output)

```sh
awk -F'\t' 'NR>1{n[$3]++} END {for(k in n) print k, n[k]}' \
  build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/summary.tsv
  # PASS 117 / INCOMPLETE 4   (results.json: 121 rows, 0 FAIL)
tail -3 build/privatebuild/aggregate-console.log
  # RESULT 117 passed, 4 failed/incomplete; …summary.tsv
  # AGGREGATE EXIT 1
awk -F'\t' 'NR>1 && $3!="PASS"' <run>/summary.tsv
  # gcc/clang test-save-header INCOMPLETE + gcc/clang test-d2s-bundle INCOMPLETE
grep -h "OK (skipped" <run>/{gcc,clang}-test-d2s-bundle.log   # OK (skipped=2) ×2
nice -n 10 python3 tools/check_test_registration.py
  # RESULT 12 candidate(s), 0 gap(s)   (exit 0)
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
  # Ran 16 tests … OK
```

## Handoff to w32-build-finish (recorded, not started)

1. The run above is complete — collect it; do not rerun. Frozen Makefile
   byte-matches live; live check_all.sh additionally parses waves 30–32
   (see drift note), so the NEXT aggregate can use it as-is.
2. Optional Linux `session_completion` lane: deliberately unregistered
   (private parent-CMake recipe; platform/apple CMake was mid-repair;
   combined claim blocked on w26-memory-review). Revisit conditions in
   docs/BUILD.md.
3. CI wiring for the five new lanes: none referenced by ci.yml yet
   (contract test green); wiring belongs to the CI owner (w28-ci-next)
   on request. `test-save-itemdb`/`test-d2s-bundle` are audit-ci=no.
4. w26-test-recipes' `run_fleet_fixture.py` `initial-save` spec cannot
   link as written (duplicate `main` when d2s_test.c is bundled into the
   single link) — see my outbox; their owned fix.

## Limits

- Snapshot proves the 19:33:07Z freeze only; peers kept editing (waves
  30–32 rosters landed mid-run) — the live tree is not claimed
  aggregate-green.
- No probe, no gameplay/boot/Apple-device/determinism/Host-Join/
  full-save/guest-resume/IOCP-parity/bundle-authenticity/real-window
  claims. The dispatch lane proves synthetic session teardown only; the
  input lane proves synthetic-window bridge behavior only.
- The dispatch negative control was proven on gcc only (owner's own
  published clang evidence stands; the lane itself is compiler-paired).
