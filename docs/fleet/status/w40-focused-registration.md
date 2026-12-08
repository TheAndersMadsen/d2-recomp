# w40-focused-registration

Updated: 2026-10-07T21:35Z — sole build-rules owner per FLEET_WAVE40
(successor to terminal w38-runtime-build; wave 39 had no build owner). No
applicable AGENTS.md exists in these paths or their ancestors.

## Current task

Register the stable w38 cooperative-exit Python gate once (it internally
builds and runs gcc AND clang, so it must not execute once per CC pass) and
the dependency-free w38 surface-owner suite as normal+sanitizer Make lanes
with the exact published sources and wrapper; keep every existing recipe
and skip semantics intact; serve the blocking w40-crt-exit Makefile DEPS
request; coordinate the registration census via the outbox without editing
the checker. No global aggregate while USER32/CRT are in root review.

## Done this wave

- `Makefile`: new `test-cooperative-exit` (`$(PYTHON)
  tests/astra_wave38/test_cooperative_exit.py` — the gate freezes its own
  core closure and internally compiles/runs its probe plus both legacy
  lanes under gcc and clang) and `test-cine-surface-owner{,-sanitize}` —
  the exact w38-surface-lease published closure in the accepted order
  (`tests/astra_wave38/cine_surface_owner_test.c` +
  `platform/host/cine_surface_owner.c` + `platform/host/cine_frame_copy.c`
  + `runtime/src/address_space.c`), `-Iruntime/include -Iplatform/host`,
  C11 `-O1 -g -Wall -Wextra -Werror`, `-pthread -Wl,--wrap=d2r_mem_unmap`
  (the single published GNU ld wrap; forwards to the real unmap),
  `timeout 30` per executable as published; sanitizer twins add the repo
  `-fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all` convention and the
  `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
  UBSAN_OPTIONS=halt_on_error=1` environment. Also
  `DEPS_crt_native := runtime/src/cpu.c` serving the w40-crt-exit outbox
  request (Blocking: yes) — without it `runtime-module-crt_native` failed
  to link (undefined `d2r_guest_stopped`). Nothing added to `test:`,
  `runtime` or `RUNTIME_EXTRA_TARGETS`; every existing recipe, control and
  INCOMPLETE-skip semantic untouched.
- `tools/check_all.sh`: roster parsing now reads `FLEET_WAVE39.md` and
  `FLEET_WAVE40.md` (catch-up through wave 40, so ownership attributes to
  the current rosters); new `single_pass` set — self-matrixing targets
  (the gate) execute exactly once per runner run (first CC pass) instead
  of once per compiler, for defaults and explicit `--target` runs alike;
  `representatives` entries attribute `test-cooperative-exit` →
  w38-exit-propagation and `test-cine-surface-owner{,-sanitize}` →
  w38-surface-lease.
- `docs/BUILD.md`: wave-40 registration section (exact closures, wrapper,
  single-pass semantics, DEPS fix, frozen proof, no-aggregate note) and
  the fleet-verification roster/single-pass description updated.
- `docs/fleet/FLEET_STATUS.md`: wave-40 dashboard section with the exact
  aggregate state (root fleet gate green; no runner aggregate; pending
  debt 71 → 74 default targets).
- `docs/fleet/outbox/w40-focused-registration.md`: RE w40-crt-exit (DEPS
  landed + verified), TO w40-user32-exit (USER32 lane deferred with
  reasons + concrete handoff), TO root (census impact, checker untouched),
  TO w40-graphics-publish (lane request observed, outside brief).
- **Not touched**: `ci.yml`, the census checker, all production sources,
  accepted seals, other owners' status/outbox files.

## Verified (exact commands + key output)

New lanes live at root, one nice-10 compiler at a time, unique out dirs:

```text
$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
    test-cine-surface-owner test-cine-surface-owner-sanitize
surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
# (×2: plain + sanitized) gcc rc=0; same four green runs with CC=clang
#   owner-gcc-g40cfBXq, owner-clang-zwstftwU
$ nice -n 10 python3 tests/astra_wave38/test_cooperative_exit.py   # rc=0
FROZEN_RUN build/w38-exit-propagation/frozen-gi4y5w3j
CODEGEN_GATES PASS: CRT and CALLOTHER/LOCK rejected
PASS: 12 generated controls + 12 zero-continuation stops; … legacy/sentinel diagnostics  (gcc+clang)
gcc legacy-dispatch: runtime dispatch: PASS / gcc legacy-process: kernel32_process: PASS
clang legacy-dispatch: runtime dispatch: PASS / clang legacy-process: kernel32_process: PASS
EVIDENCE_HASH_CHECK PASS / FROZEN_HASH_CHECK PASS / LIVE_DRIFT []   # 48 case lines total
$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR=…/deps-gcc-da4Br4Bi/build runtime-module-crt_native
crt_native: 378011 property/ABI cases, 0 lifted comparisons, 34 proposed overrides PASS
PASS runtime/crt_native        # rc=0; identical PASS with CC=clang
```

Frozen focused proof (freezes closures + the Makefile/host.mk that register
the lanes, runs the real make targets inside the snapshot, gcc then clang):

```text
$ nice -n 10 python3 build/w40-focused-registration/verify.py
RUN …/build/w40-focused-registration/frozen-egbyh0su
gcc make rc 0 PASS groups 6 gate case lines 48
clang make rc 0 PASS groups 6 gate case lines 48
DRIFT []
VERIFY PASS frozen-egbyh0su
```

Runner discovery, single-pass dedup and attribution:

```text
$ nice -n 10 tools/check_all.sh --list   # diff vs pre-edit: exactly
> test-cine-surface-owner / -sanitize / test-cooperative-exit (nothing else)
$ nice -n 10 tools/check_all.sh --cc gcc --cc clang --target test-cooperative-exit \
    --out-parent build/w40-focused-registration/check-single
PASS gcc test-cooperative-exit 6.35s owner=w38-exit-propagation … RESULT 2 passed, 0 failed/incomplete
$ nice -n 10 tools/check_all.sh --cc gcc --target test-cine-surface-owner \
    --target test-cine-surface-owner-sanitize --out-parent build/w40-focused-registration/check-owner
PASS gcc test-cine-surface-owner           0.43s owner=w38-surface-lease
PASS gcc test-cine-surface-owner-sanitize  0.77s owner=w38-surface-lease … RESULT 3 passed
```

Registration + census + contracts + preserved recipes:

```text
$ python3 tools/check_test_registration.py --candidate \
    tests/astra_wave38/cine_surface_owner_test.c --candidate \
    tests/astra_wave38/test_cooperative_exit.py
REGISTERED … [targets: test-cine-surface-owner,test-cine-surface-owner-sanitize]  ci=no
REGISTERED … [targets: test-cooperative-exit]  ci=no
RESULT 2 candidate(s), 0 gap(s)
$ python3 tools/check_test_registration.py            # default curated census
RESULT 16 candidate(s), 3 gap(s)   # unchanged published state; checker not edited
$ PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave37/test_registration_census.py
Ran 8 tests … OK
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
… OK          # 16 tests, ci.yml untouched
$ nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
… OK          # 28 tests
$ python3 tools/check_doc_links.py --root .
check_doc_links: clean — no broken repository links (0 broken)
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR=…/preserved-gcc-*/build \
    test-cine-frame-copy test-cine-frame-copy-sanitize test-cine-frame-session
cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)  ×2
cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
```

Existing runtime targets root pass after w39 quiesce (fleet gate, with the
w40 USER32 edits and this wave's DEPS fix in the tree):

```text
$ nice -n 10 make --no-print-directory -k -j3 BUILD_DIR=…/root-aggregate-QULlMblq/build poc test runtime
rc=0; 24/24 `PASS runtime/...` (incl. crt_native, user32shim), test 24 tests OK, fib(10) = 55
```

## Explicit aggregate state

The root fleet gate above is **not** a whole-tree green claim: no global
runner aggregate was started, collected or extended this wave because
w40 USER32/CRT exit work is in root review (w40-user32-exit
ready-to-commit; w40-crt-exit pending dependency integration). Latest
frozen aggregate remains
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3` (117 PASS / 0
FAIL / 4 INCOMPLETE) — nothing re-run or rehashed. Pending-aggregate debt
for the next build owner: the wave-36 cine-frame lanes, the wave-38
runtime lanes and this wave's three targets join it (runner defaults grow
71 → 74 targets ⇒ ~149 rows including apple-core ×2 and repo-guard),
measured with everything that drifted after 19:33Z once USER32/CRT
review settles.

## READY TO COMMIT

Files (all complete and green):
- `Makefile`
- `tools/check_all.sh`
- `docs/BUILD.md`
- `docs/fleet/FLEET_STATUS.md`
- `docs/fleet/status/w40-focused-registration.md`
- `docs/fleet/outbox/w40-focused-registration.md`

Commit-ordering dependency (for root): the new lanes reference still-
**untracked** files `tests/astra_wave38/cine_surface_owner_test.c`,
`platform/host/cine_surface_owner.{c,h}`, `platform/host/cine_frame_copy.{c,h}`
(w38-surface-lease), `tests/astra_wave38/test_cooperative_exit.py` and
`tools/recomp/pcodelift.py` (w38-exit-propagation), and
`runtime/src/crt_native{,_test}.c` (w40-crt-exit); those must land in the
same or an earlier commit or the registered lanes reference absent files
from a clean checkout.

Orchestrator verify commands:

```sh
out=$(mktemp -d build/w40-focused-registration/verify-XXXXXX)
nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build-gcc" \
  test-cooperative-exit test-cine-surface-owner test-cine-surface-owner-sanitize \
  runtime-module-crt_native
nice -n 10 python3 build/w40-focused-registration/verify.py
nice -n 10 make --no-print-directory -k -j3 BUILD_DIR="$out/root/build" poc test runtime
nice -n 10 python3 tools/repo_guard.py tree
python3 tools/check_test_registration.py --candidate \
  tests/astra_wave38/cine_surface_owner_test.c --candidate \
  tests/astra_wave38/test_cooperative_exit.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave37/test_registration_census.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
nice -n 10 python3 tools/check_doc_links.py --root .
```

Non-claims: the lanes prove the frozen cooperative-exit core (generated
controls, zero-continuation stops, CRT/CALLOTHER codegen gates, capability
rejection, legacy-lane continuity) and the standalone surface
allocation/lock owner only. No Glide integration, provider composition,
playback or media activation, USER32/CRT production admission, boot,
shutdown, live-game, gameplay, Apple-device or whole-aggregate acceptance
follows. Never infer game completion from fixture passes.

## Limits / honest state

- Lane verdicts bind to each run's own frozen closure; USER32/CRT sources
  are in root review and further edits by their owners invalidate nothing
  here (neither new lane links them) but the whole-tree state remains
  unclaimed.
- The gate's make lane runs its full internal two-compiler aggregate
  (~6s observed); under heavy load the runner `--timeout` default (900s)
  still applies per target.
- `timeout 30` per surface executable is the owner's published bound.
- No TSan lane (owners published none); no probe/boot run; the curated
  census was deliberately not extended (checker not mine to edit).
- The deferred USER32 lane request is recorded in my outbox with the
  exact closure for the next build owner.

## Next

- After USER32/CRT review settles: next build owner runs the pending
  frozen aggregate (exact debt above) and registers the w40 USER32
  fixture per my outbox handoff.
- Optional CI wiring for the three new targets stays a proposal to the
  CI owner; I make no CI claim (`ci=no` in the registration audit).
