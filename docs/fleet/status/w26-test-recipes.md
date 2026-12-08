# w26-test-recipes status

Current task: focused-fixture runner for completed wave24/25 audio/dispatch/
save-boundary/initial-save regressions (wave26 roster).

## DONE — runner + tests + doc complete, one real lane verified

- `tools/run_fleet_fixture.py`: allowlisted focused-fixture runner. Freezes
  each fixture's exact published link set into a unique mktemp run dir
  (`inputs-sha256.json`, post-run drift), compiles sequentially under
  `nice -n 10` with published flag order, selectable `--cc` (repeatable,
  one compiler at a time) and `--sanitize {plain,asan-ubsan}`, bounded
  timeouts, all-subprocess-argv (no shell, no Makefile, stdlib only).
  Classifies PASS / FAIL(stage) / DEPENDENCY_MISSING / MISSING_SOURCES with
  exit 0/1/2 — failures and dependency gaps never conflate.
- `tests/astra_wave26/test_run_fleet_fixture.py`: 19 synthetic tests, all
  authored temp fixtures (no published fixture compiled, global allowlist
  never mutated). OK in ~1.3 s.
- `docs/fleet/FOCUSED_FIXTURES.md`: allowlist table with the four exact
  published link sets + doc references, usage, guarantees, executed
  evidence, limits.

## Verified (commands + key output)

```
$ nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py
Ran 19 tests in 1.334s
OK

$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture save-boundary --cc gcc
RUN build/w26-test-recipes/20261007T190536Z-5kslx5k2
save-boundary      gcc      plain       PASS
RESULT 1 passed, 0 failed, 0 not run (dependency/source)
run log: save_boundary: 1024 bytes, 259 body prefixes, 1728 parses,
         1643 partial failures cleaned, 6126 checks, 0 failures  (exit 0)

$ python3 tools/run_fleet_fixture.py --fixture save-boundary --cc no-such-compiler-xyz
save-boundary      no-such-compiler-xyz plain  DEPENDENCY_MISSING (compiler not found: ...)
EXIT=2 (no compile attempted)

$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Compile log equals the published SAVE_BOUNDARY_RESULTS.md recipe; drift [].

## Boundaries honored

No Makefile/CI/registration edits (proposal in outbox). No canonical/boot
builds, no game assets, no git writes, no installs, no nested delegation, no
schedules. One compiler at a time; all heavy work `nice -n 10`. Active
owners untouched (audio_stub/Winshim/cine_binding w23; address_space w24;
host lifecycle w25; canonical builds w24-world-play). Only the one bounded
real lane was run (save-boundary gcc plain); no suite repeats.

## READY TO COMMIT

Files (all complete and green):
- tools/run_fleet_fixture.py
- tests/astra_wave26/test_run_fleet_fixture.py
- docs/fleet/FOCUSED_FIXTURES.md
- docs/fleet/status/w26-test-recipes.md
- docs/fleet/outbox/w26-test-recipes.md

Verify commands:
1. `nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py`  → OK
2. `nice -n 10 python3 tools/run_fleet_fixture.py --fixture save-boundary`  → PASS, exit 0
3. `nice -n 10 python3 tools/repo_guard.py tree`  → clean

Known limits: sanitizer mode verified on authored fixtures only (exact real
command: `nice -n 10 python3 tools/run_fleet_fixture.py --fixture
save-boundary --cc gcc --sanitize asan-ubsan`); audio lane needs SDL3 via
pkg-config (absent → DEPENDENCY_MISSING, exit 2). Not registered in
Makefile/CI — build owner decision.
