# w42-census-update

Updated: 2026-10-07 (wave 42). Successor census maintenance per FLEET_WAVE42;
read w40-focused-registration status/outbox and w41-exit-ci status/outbox
before touching anything. No applicable AGENTS.md in these paths.

## Current task

Complete. Curated registration census extended 16 → 18 with the two
completed wave-38 tests (cooperative-exit gate, cine surface owner) using
the existing parser — no checker semantics changed; gate observed ci=yes
(w41-exit-ci synthetic-job wiring), surface owner honestly ci=no; the three
wave-37 manual gaps stay honest; no wave-42 build claimed registered; no
global aggregate, no docs snapshot tests, production tests/Makefile/CI
read-only.

## Done this wave

- `tools/check_test_registration.py`: +2 curated entries (wave-42 section,
  one entry each per the w40-focused-registration census handoff "TO root"):
  `tests/astra_wave38/test_cooperative_exit.py` (provenance w38-exit-
  propagation / w40-focused-registration lane / w41-exit-ci wiring; direct
  fallback command) and `tests/astra_wave38/cine_surface_owner_test.c`
  (provenance w38-surface-lease / w40 lane pair; fallback = the exact
  w40-published six-piece closure compiled directly, gcc lane,
  --wrap=d2r_mem_unmap, timeout 30). Both entries carry evidence kinds;
  fallbacks are withheld while REGISTERED. In-flight wave-42 registrations
  deliberately NOT curated.
- `tests/astra_wave42/test_registration_delta.py` (new): 7 focused checks —
  live pins (gate REGISTERED via exactly `test-cooperative-exit` + ci=yes;
  surface owner REGISTERED via exactly the `test-cine-surface-owner{,-sanitize}`
  pair + ci=no; 3 MANUAL_ONLY gaps with verbatim commands; audit stays
  exit 2; no `tests/astra_wave42/` candidate and no wave-42 target claimed)
  plus synthetic drift fixtures proving curated-fallback semantics on the
  existing parser (lane deletion / wrong link set flip to MANUAL_ONLY with
  the published command, never UNREGISTERED).
- `docs/fleet/REGISTRATION_CENSUS_W42.md` (new): census narrative, SHA256
  snapshot pins, delta table, honest regression state including the one
  expected w37 pin divergence (below), limits.
- `docs/fleet/status/w42-census-update.md`, `docs/fleet/outbox/w42-census-update.md`.
- **Not touched**: Makefile, tools/check_all.sh, ci.yml, host.mk, all
  production sources, tests/test_test_registration.py,
  tests/astra_wave37/test_registration_census.py (not mine — the pinned
  REGISTERED-count divergence is reported + proposed, not edited), every
  other owner's status/outbox.

## Verified (exact commands + key output; final re-run of the exact tree state)

```text
$ python3 tools/check_test_registration.py
REGISTERED  tests/astra_wave38/cine_surface_owner_test.c  [targets: test-cine-surface-owner,test-cine-surface-owner-sanitize]  ci=no
REGISTERED  tests/astra_wave38/test_cooperative_exit.py   [targets: test-cooperative-exit]  ci=yes
RESULT 18 candidate(s), 3 gap(s)                     # exit 2 — the honest gate

$ python3 tools/check_test_registration.py --candidate tests/astra_wave38/test_cooperative_exit.py --candidate tests/astra_wave38/cine_surface_owner_test.c
RESULT 2 candidate(s), 0 gap(s)                      # exit 0

$ nice -n 10 python3 tests/astra_wave38/test_cooperative_exit.py
… clang legacy-process: kernel32_process: PASS / EVIDENCE_HASH_CHECK PASS / FROZEN_HASH_CHECK PASS / LIVE_DRIFT []
gate-exit=0

$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR=build/w42-census-update/owner-gcc-3PtrM7/build \
    test-cine-surface-owner test-cine-surface-owner-sanitize
surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
owner-exit=0   # both lanes, gcc, unique dir

# curated surface-owner fallback command, verbatim from the table:
$ O=$(mktemp -d build/w42-census-update/regcheck-XXXXXX) && nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror \
    -Iruntime/include -Iplatform/host tests/astra_wave38/cine_surface_owner_test.c \
    platform/host/cine_surface_owner.c platform/host/cine_frame_copy.c runtime/src/address_space.c \
    -o "$O/cine_surface_owner_test" -pthread -Wl,--wrap=d2r_mem_unmap && timeout 30 "$O/cine_surface_owner_test"
surface owner: PASS … / standalone opt-in proof only
fallback-exit=0

$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave42/test_registration_delta.py
Ran 7 tests in 0.377s — OK

$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/test_test_registration.py
Ran 20 tests in 1.132s — OK

$ PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave37/test_registration_census.py
Ran 8 tests — FAILED (failures=1)
FAIL: test_wave37_manual_candidates_report_actual_gaps … AssertionError: 15 != 13
# expected, understood, reported: the directed census growth 16 → 18 makes
# the live REGISTERED count 15; that test pins 13. Every other assertion in
# it passes. Not my file to edit — see outbox proposal to root.

$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Explicit non-claims

No wave-42 build registered or claimed (the in-flight USER32 exit lane is
w42-build-integration's; pinned out of census scope). No global aggregate,
no runner run, no remote CI run, no boot/gameplay claim, no manual-gap
closure. Registration here is build-wiring bookkeeping, not coverage of any
manual suite. Both new entries bind to the pinned snapshot hashes in
docs/fleet/REGISTRATION_CENSUS_W42.md; the Makefile/ci.yml are actively
owned by w42-build-integration, so later classification must re-run.

## READY TO COMMIT

Files (all complete and green; the w37 pin divergence is documented, not a
defect of these files):
- `tools/check_test_registration.py`
- `tests/astra_wave42/test_registration_delta.py`
- `docs/fleet/REGISTRATION_CENSUS_W42.md`
- `docs/fleet/status/w42-census-update.md`
- `docs/fleet/outbox/w42-census-update.md`

Orchestrator verify commands:

```sh
python3 tools/check_test_registration.py                 # 18 candidate(s), 3 gap(s), exit 2
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave42/test_registration_delta.py  # 7 OK
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/test_test_registration.py                # 20 OK
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave37/test_registration_census.py # 7/8, pinned count (see outbox)
nice -n 10 python3 tools/repo_guard.py tree              # clean
```

## Limits / honest state

- The w37 census regression carries one expected pinned-count failure until
  its owner (terminal w39-caller-ci was the last editor; nobody owns it this
  wave) re-pins — proposal routed to root in my outbox with the minimal diff.
- Snapshot pins bind to 2026-10-07 tree state; peers are mutating the
  Makefile concurrently.
- One-compiler audit budget for the surface-owner re-run (gcc; the gate
  covers gcc+clang internally per its published design). Owner clang/san
  evidence cited, not re-measured beyond the gcc sanitize lane.

## Next

- Root (or the next census owner) re-pins the w37 REGISTERED count; then
  tests/astra_wave42/test_registration_delta.py is the live census pin.
- After w42-build-integration's USER32 lane completes and root extends a
  census brief, `tests/astra_wave40/user32_cooperative_exit_test.c` is the
  natural next curated entry (same one-entry-each pattern).
