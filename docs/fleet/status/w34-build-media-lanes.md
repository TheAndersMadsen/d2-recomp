# w34-build-media-lanes — status

Updated: 2026-10-07T20:07Z

## Current task

FLEET_WAVE34 build-rules owner (successor to completed w32-build-finish).
Wave mission: register the two completed wave-31 media lanes (cine-rate,
audio-async) with exact published frozen link sets and proper dependency
skip semantics, focused gcc/clang proof only, no full aggregate while
other owners are active.

**State: lanes registered and verified; docs updated; READY TO COMMIT for
the four owned files below.** No frozen aggregate was started; the frozen
aggregate remains `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(117 PASS / 0 FAIL / 4 INCOMPLETE, 121 rows) — untouched, no rehash.

## Last verified results (commands + key output)

All commands run from repo root; sequential, one `nice -n 10` compiler at
a time; unique output dir `build/w34-build-media-lanes/20261007T200432Z-focused/`.

1. Discovery (new lanes are default aggregate targets; defaults 59 → 63):
   `PATH="$PWD/build/apple-shell/tools-venv/bin:$PATH" tools/check_all.sh --list`
   → includes `test-audio-async test-audio-async-sanitize test-cine-rate
   test-cine-rate-sanitize`; exit 0.
2. Cine-rate, gcc then clang, plain + sanitize (per compiler):
   `nice -n 10 make --no-print-directory CC=<cc> CFLAGS='-std=c11 -O1 -g
   -Wall -Wextra -Werror' BUILD_DIR=<run>/cine-rate-<cc> test-cine-rate
   [test-cine-rate-sanitize]` → exit 0 ×4; per run:
   `metadata structural/query: PASS …`, `bink lifecycle: PASS …`,
   `rate: PASS …`, `real clock: SKIP (no private sample supplied)`.
3. Audio-async, gcc then clang, plain + sanitize (per compiler):
   `nice -n 10 make --no-print-directory CC=<cc> CFLAGS=… 
   BUILD_DIR=<run>/audio-async-<cc> test-audio-async
   [test-audio-async-sanitize]` → exit 0 ×4; per run:
   `audio async: stop PASS held callback, guest join, close once, arena last`,
   `audio async: natural PASS …`,
   `audio async lifecycle: PASS SDL dummy / real COM PCM / session teardown`,
   `audio-async: skip-close negative control tripped as published
   (exit 1, atomic_load(&p->active) == 0) — expected-fail evidence, not a
   lane failure`.
4. Registration audit: `nice -n 10 python3 tools/check_test_registration.py`
   → `RESULT 12 candidate(s), 0 gap(s)` (unchanged).
5. CI lane contract: `PYTHONDONTWRITEBYTECODE=1 python3
   tests/astra_wave25/test_ci_lane_contract.py` → `Ran 16 tests … OK`.
6. repo-guard: `python3 tools/repo_guard.py tree` → clean, 0 violations.
7. Drift (live vs owner-frozen): audio-async closure 38/38 inputs
   byte-identical to `build/w31-audio-async/run-i7t_0nvr/inputs.json`;
   cine-rate closure matches `verify-gvo1zijv/hashes.json` except
   `platform/host/cine_binding.{c,h}` (live `d3dc211b…`/`eee634bc…`;
   w34-cine-playback-adapter in-flight ownership per FLEET_WAVE34).

## READY TO COMMIT — exact file list

- `Makefile` — new `test-cine-rate{,-sanitize}` and
  `test-audio-async{,-sanitize}` lanes (exact published link sets;
  negative control expected-fail inside the audio lane; 15s timeouts).
- `tools/check_all.sh` — representatives for the two lanes; roster
  parsing extended to `FLEET_WAVE33.md`/`FLEET_WAVE34.md`.
- `docs/BUILD.md` — wave-31 media lane registration section
  (recipes, skip semantics, live-vs-frozen, open optional requests, CI
  proposal).
- `docs/fleet/FLEET_STATUS.md` — wave-34 registration section; header
  updated to wave 29/32/34.

Verify commands for the orchestrator: items 1–6 above.

## Not done / open

- No full aggregate (mission: none while other owners active). Next
  aggregate will measure 129 rows incl. the 8 new ones.
- Optional registrations recorded as open, not served: apple-geometry
  regression, `run_fleet_fixture.py` lanes + expected-fail control,
  cine-frame-session (see docs/BUILD.md).
- CI wiring for the four new targets: proposal only (w28-ci-next owns
  `ci.yml`).
