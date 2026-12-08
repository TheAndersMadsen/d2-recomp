# w42-build-integration

Updated: 2026-10-07T21:50Z — sole build-rules owner per FLEET_WAVE42
(successor to terminal w40-focused-registration; wave 41 had no Makefile
owner). No applicable AGENTS.md exists in these paths or their ancestors.

## Current task

Register the w40 USER32 fixture lane w40-focused-registration deferred in
its outbox handoff, using the exact published closure; keep `single_pass`
and every prior lane intact; extend roster attribution through wave 42;
coordinate w42-registration-delta and w42-census-update; freeze source and
run one bounded focused verification. No aggregate unless dependencies
complete (they did not); no mutable global compilation; no boot.

## Done this wave

- `Makefile`: new `test-user32-cooperative-exit{,-sanitize}` — the exact
  w40-user32-exit published closure: `tests/astra_wave40/
  user32_cooperative_exit_test.c` + exactly
  `runtime/src/{user32_adapters,user32shim,dispatch,cpu,pe_image,
  address_space}.c`, `-Iruntime/include`, `-pthread`, C11
  `-O1 -Wall -Wextra -Werror` (the repo lane pattern `$(CFLAGS) -O1
  -Werror`), no generated contracts, no other dependency, no timeout
  wrapper (the fixture alarms its own deadlocks); sanitizer twin carries
  the repo `-fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all` convention with the standard
  `ASAN_OPTIONS`/`UBSAN_OPTIONS` environment. Header deps are
  `$(WINSHIM_SEMANTICS_HDRS)` like the sibling runtime-source lanes.
  Nothing added to `test:`, `runtime` or `RUNTIME_EXTRA_TARGETS`; every
  existing recipe, control and INCOMPLETE-skip semantic untouched.
- `tools/check_all.sh`: roster parsing now reads `FLEET_WAVE41.md` and
  `FLEET_WAVE42.md` (attribution catch-up through wave 42; e.g.
  `runtime/src/dispatch.c` → w42-worker-dispatch,
  `runtime/src/winshim.c` → w41-worker-stop-binding, my four owned files
  → w42-build-integration); new `representatives` entry
  `test-user32-cooperative-exit` → `tests/astra_wave40/
  user32_cooperative_exit_test.c` (its `-sanitize` twin resolves via the
  runner's existing removesuffix rule). The `single_pass` set is
  untouched (`test-cooperative-exit` only — the new lane is a plain
  per-compiler C lane by its published semantics).
- `docs/BUILD.md`: wave-42 registration section (exact closure, sanitizer
  convention, proof-of-scope, roster catch-up, no-aggregate condition,
  focused-verification discipline) and the fleet-verification roster
  range updated to wave 42.
- `docs/fleet/FLEET_STATUS.md`: wave-42 dashboard section with the exact
  aggregate state, the inherited CI contract failure, and succession.
- `docs/fleet/outbox/w42-build-integration.md`: RE w40-user32-exit
  (registration landed), TO w42-worker-dispatch (their fixture proposal
  deferred with reasons; bytes covered), TO w42-registration-delta
  (successor addressee + current state), TO w42-census-update (census
  neutrality), TO root (commit list, inherited failure, aggregate
  conditions).
- **Not touched**: `ci.yml`, the wave-25 contract test, the registration
  checker, all production sources, accepted seals, other owners'
  status/outbox files, `platform/host/host.mk`.

## Verified (exact commands + key output)

New lanes live at root, one nice-10 compiler at a time, unique out dirs:

```text
$ out=$(mktemp -d build/w42-build-integration/live-gcc-XXXXXX)
$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
    test-user32-cooperative-exit test-user32-cooperative-exit-sanitize
PASS: 11 normal + 11 stopped + 11 legacy cases; nested ShowWindow/DestroyWindow; lock/depth recovery
PASS: 11 normal + 11 stopped + 11 legacy cases; nested ShowWindow/DestroyWindow; lock/depth recovery
# rc=0 (plain + sanitized); identical four green runs with CC=clang
#   live-gcc-LhmIKS, live-clang-szBchL
```

Frozen focused proof (freezes the closure + the Makefile/host.mk that
register the lanes, runs the real make targets inside the snapshot, gcc
then clang, reports drift):

```text
$ nice -n 10 python3 build/w42-build-integration/verify.py
RUN …/build/w42-build-integration/frozen-w4yhwzo7
gcc make rc 0 fixture PASS lines 2
clang make rc 0 fixture PASS lines 2
DRIFT []
VERIFY PASS frozen-w4yhwzo7
```

Runner discovery, per-compiler lanes and attribution:

```text
$ nice -n 10 tools/check_all.sh --list
# 76 default targets = w40's published 74 + exactly
# test-user32-cooperative-exit / -sanitize (nothing else)
$ nice -n 10 tools/check_all.sh --cc gcc --cc clang \
    --target test-user32-cooperative-exit \
    --target test-user32-cooperative-exit-sanitize \
    --out-parent build/w42-build-integration/check-user32
PASS gcc   test-user32-cooperative-exit             1.41s owner=w40-user32-exit
PASS gcc   test-user32-cooperative-exit-sanitize    2.58s owner=w40-user32-exit
PASS clang test-user32-cooperative-exit             1.12s owner=w40-user32-exit
PASS clang test-user32-cooperative-exit-sanitize    2.03s owner=w40-user32-exit
PASS python repo-guard                              0.07s owner=w42-build-integration
RESULT 5 passed, 0 failed/incomplete
```

Registration + census + preserved lanes:

```text
$ python3 tools/check_test_registration.py --candidate \
    tests/astra_wave40/user32_cooperative_exit_test.c
REGISTERED … [targets: test-user32-cooperative-exit,
test-user32-cooperative-exit-sanitize]  ci=no
RESULT 1 candidate(s), 0 gap(s)
$ python3 tools/check_test_registration.py            # default census
RESULT 16 candidate(s), 3 gap(s)   # unchanged published state
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 \
    tests/astra_wave37/test_registration_census.py
OK                                                    # 8 tests
$ nice -n 10 tests/astra_wave35/test_ci_media_lanes.py → OK   # 28 tests
$ nice -n 10 make --no-print-directory -k CC=gcc BUILD_DIR=…/preserved-gcc-*/build \
    test-cine-surface-owner test-cine-surface-owner-sanitize runtime-module-crt_native
surface owner: PASS … (×2) ; crt_native: 378011 property/ABI cases … PASS
PASS runtime/crt_native                               # rc=0
$ python3 tools/check_doc_links.py --root .
check_doc_links: clean — no broken repository links (0 broken)
```

## Inherited failure (recorded, not hidden, not mine to fix)

`PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave25/test_ci_lane_contract.py`
→ `FAILED (failures=1)`: `test_synthetic_job_is_synthetic_only` finds the
literal `'priv/'` in the synthetic-job **comment text** w41-exit-ci added
to `ci.yml` ("no priv/ access", ci.yml line 130). This predates and is
independent of my edits (I touched neither file; HEAD's single `priv/`
sits in the file preamble outside the job, so HEAD passes). The other 15
contract tests pass, including the Makefile-derived double-registration
and sanitize-twin checks against my new lanes. Fix proposal recorded to
root: CI owner rewords the comment or the test strips comments first.

## Explicit aggregate state

**No aggregate was started.** Dependencies are not complete: nine wave-42
owners (census-update, registration-delta, certificate-review,
cine-full-chain, commit-closure, packed-recipe, new-host-headers,
media-teardown-check, memory-gate-review; worker-binding-review reported
findings without a terminal status) have no terminal reports, w40/w41
root-review edits remain uncommitted, and the inherited contract failure
above is unresolved. w42-worker-dispatch published DONE (frozen
`verified-z4xunvej`, live drift `[]`); its dispatch.c/dispatch.h bytes are
covered by my frozen proof `frozen-w4yhwzo7` (DRIFT `[]`). Pending debt
for the ONE serial aggregate, once the conditions in my outbox to root
hold: defaults 74 → 76 targets ⇒ ~155 rows including apple-core ×2 and
repo-guard, plus everything that drifted after
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3` (117 PASS / 0
FAIL / 4 INCOMPLETE) — nothing in it was re-run or rehashed.

## READY TO COMMIT

Files (all complete and green):
- `Makefile`
- `tools/check_all.sh`
- `docs/BUILD.md`
- `docs/fleet/FLEET_STATUS.md`
- `docs/fleet/status/w42-build-integration.md`
- `docs/fleet/outbox/w42-build-integration.md`

Commit-ordering dependency (for root): the new lanes reference
`tests/astra_wave40/user32_cooperative_exit_test.c` (untracked,
w40-user32-exit) and `runtime/src/user32_adapters.c` /
`runtime/src/user32shim.c` (modified, in root review); those must land in
the same or an earlier commit or the registered lanes reference absent
files from a clean checkout.

Orchestrator verify commands (focused; no global make requirement this
wave — root integrates):

```sh
out=$(mktemp -d build/w42-build-integration/verify-XXXXXX)
nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build-gcc" \
  test-user32-cooperative-exit test-user32-cooperative-exit-sanitize
nice -n 10 make --no-print-directory CC=clang BUILD_DIR="$out/build-clang" \
  test-user32-cooperative-exit test-user32-cooperative-exit-sanitize
nice -n 10 python3 build/w42-build-integration/verify.py
nice -n 10 tools/check_all.sh --list | grep user32-cooperative
nice -n 10 tools/check_all.sh --cc gcc --target test-user32-cooperative-exit \
  --target test-user32-cooperative-exit-sanitize \
  --out-parent build/w42-build-integration/check-verify
python3 tools/check_test_registration.py --candidate \
  tests/astra_wave40/user32_cooperative_exit_test.c
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave37/test_registration_census.py
nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
python3 tools/check_doc_links.py --root .
python3 tools/repo_guard.py tree
```

Non-claims: the lanes prove the authored USER32 callback stop-propagation
fixture (11 normal + 11 stopped + 11 legacy cases, nested
ShowWindow/DestroyWindow, lock/depth recovery) on the frozen closure only.
No production USER32/CRT admission, certificate assembly, CreateThread
certification, worker-adapter integration, Glide/media integration,
playback, boot, shutdown, live-game, gameplay, Apple-device or
whole-aggregate acceptance follows. Never infer game completion from
fixture passes.

## Limits / honest state

- Lane verdicts bind to each run's own frozen closure; owners may keep
  editing linked sources (dispatch.c, cpu.c, user32*.c) — that invalidates
  nothing here but re-binds future runs.
- The inherited `ci.yml` synthetic-job contract failure is open; 15/16
  contract tests pass; I own neither file.
- No TSan lane (owner published none); no probe/boot run; the curated
  census was deliberately not extended (checker owned by
  w42-census-update).
- w42-worker-dispatch's fixture registration and any
  w42-registration-delta accepted groups are future Makefile work,
  recorded in my outbox.

## Next

- Serve w42-registration-delta's accepted minimal target groups when they
  land (addressee: w42-build-integration).
- After the outbox-to-root aggregate conditions hold: run the ONE serial
  frozen aggregate (76 targets ⇒ ~155 rows) against a fresh closure.
- Next build-owner round: register the w42-worker-dispatch fixture from
  its recorded closure once its files are committed.
