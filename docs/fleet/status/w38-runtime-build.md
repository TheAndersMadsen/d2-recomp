# w38-runtime-build

Updated: 2026-10-07T21:05Z — sole build-rules owner per FLEET_WAVE38
(successor to terminal w36-build-frame-lanes). No applicable AGENTS.md
exists in these paths or their ancestors.

## Current task

Register the completed w37 `game_runtime_prepare_test` as focused
normal+sanitizer Makefile lanes with the exact real runtime sources and
linker wrappers (provenance: `build/w37-runtime-thread-adoption/verify.py`,
snapshot `verify-p27adph9`), extend `check_all.sh` roster parsing through
wave 38, and serve the w38-runtime-review optional lane request. No global
aggregate this round; w38-exit-propagation mutates CPU/dispatch/process.

## Done this wave

- `Makefile`: new `test-game-runtime-prepare{,-sanitize}` and
  `test-runtime-retirement-review{,-sanitize}` — the exact published
  frozen link set (22 sources: `game_runtime.c` + w33/w38 test fixture +
  core six + all 14 real registrar adapters) and the published 24 linker
  wraps (14 registrar hooks, shim/ordinal, dispatch_add_image,
  registry_import, kernel32_files_set_current_directory, munmap, and the
  four group/join/unmap wrappers `d2r_thread_group_begin`,
  `d2r_thread_group_end`, `pthread_join`, `d2r_mem_unmap`), owner flags
  `-O0 -g -Wall -Wextra -Werror -fno-strict-aliasing -pthread -lm`,
  `timeout 25` per executable as published. Review lane uses
  `tests/astra_wave38/runtime_retirement_review.c` as the single test TU
  (it `#include`s the w33 fixture — never linked twice). Sanitizer twins
  add the repo `-fno-sanitize-recover=all` convention plus the owners'
  published ASan/UBSan env. Existing media/frame lanes, their controls
  and all INCOMPLETE semantics untouched; nothing added to `test:`,
  `runtime` or `RUNTIME_EXTRA_TARGETS`.
- `tools/check_all.sh`: roster parsing now reads `FLEET_WAVE37.md` and
  `FLEET_WAVE38.md`; the two new lanes attribute to their fixture owners.
- `docs/BUILD.md`: wave-38 registration section (exact link set, wrappers,
  provenance, evidence, no-aggregate note); roster description through
  FLEET_WAVE38.
- `docs/fleet/FLEET_STATUS.md`: wave-38 dashboard section with the exact
  pending-aggregate debt and the explicit no-aggregate / not-green claims.
- **Not touched**: `ci.yml` (wiring proposed to w38-frame-ci), all
  production sources, accepted seals, other owners' status files.

## Verified (exact commands + key output)

Live focused lanes, one nice-10 compiler at a time, unique out dirs
(`build/w38-runtime-build/focused-gcc-PO0rgw`, `focused-clang-US3JX2`;
full logs `build/w38-runtime-build/focused-{gcc,clang}.log`):

```text
$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
    test-game-runtime-prepare test-game-runtime-prepare-sanitize \
    test-runtime-retirement-review test-runtime-retirement-review-sanitize
# rc=0; 14 PASS groups; six prepare/retire PASS groups + expected
# "d2r-user32-adapters: registering USER32.dll!ChangeDisplaySettingsA failed"
#   (injected failure inside a passing run) ×2 lanes, and
# "PASS two native join failures retain group, allocations, config and token;
#  retry performs one real join, cleanup and group end; retire is idempotent" ×2
$ # same command with CC=clang → rc=0, same 14 PASS groups
```

Frozen closure (freezes the 22 sources + all runtime headers + the
Makefile/host.mk that register the lanes, hashes them, then runs the real
make lanes inside the copy):

```text
$ python3 build/w38-runtime-build/verify.py
RUN .../build/w38-runtime-build/verify-u6gs4imm
gcc make rc 0 PASS groups 14
clang make rc 0 PASS groups 14
DRIFT []
```

Runner discovery + attribution:

```text
$ nice -n 10 tools/check_all.sh --list | grep -E 'game-runtime|retirement'
test-game-runtime-prepare
test-game-runtime-prepare-sanitize
test-runtime-retirement-review
test-runtime-retirement-review-sanitize
$ nice -n 10 tools/check_all.sh --cc gcc --target test-game-runtime-prepare \
    --target test-game-runtime-prepare-sanitize \
    --target test-runtime-retirement-review \
    --target test-runtime-retirement-review-sanitize \
    --out-parent build/w38-runtime-build/check
PASS gcc test-game-runtime-prepare          2.66s owner=w37-runtime-thread-adoption
PASS gcc test-game-runtime-prepare-sanitize 4.53s owner=w37-runtime-thread-adoption
PASS gcc test-runtime-retirement-review     1.89s owner=w38-runtime-review
PASS gcc test-runtime-retirement-review-sanitize 3.70s owner=w38-runtime-review
PASS python repo-guard                      0.07s owner=w38-runtime-build
RESULT 5 passed, 0 failed/incomplete   (check/20261007T204511Z-h0iobpbu)
```

Link-set exactness: the expanded `make -n` lane command token-diffed
against the w37 owner's sealed `gcc.command` differs only by the driver
tokens (`nice -n 10`, output path): same 22 sources, same 24 wraps, same
flags.

Registration + guards:

```text
$ python3 tools/check_test_registration.py --candidate \
    tests/astra_wave33/game_runtime_prepare_test.c --candidate \
    tests/astra_wave38/runtime_retirement_review.c
REGISTERED tests/astra_wave33/game_runtime_prepare_test.c
           [targets: test-game-runtime-prepare,test-game-runtime-prepare-sanitize]
REGISTERED tests/astra_wave38/runtime_retirement_review.c
           [targets: test-runtime-retirement-review,test-runtime-retirement-review-sanitize]
RESULT 2 candidate(s), 0 gap(s)
$ python3 tools/check_test_registration.py          # default curated census
RESULT 16 candidate(s), 4 gap(s)   # = w37-registration-census published state
                                    # (4 documented MANUAL_ONLY rows); no new gap
$ python3 tools/check_doc_links.py --root .
check_doc_links: clean — no broken repository links (0 broken)
$ PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave25/test_ci_lane_contract.py
Ran 16 tests … OK
$ python3 tests/astra_wave35/test_ci_media_lanes.py
Ran 28 tests … OK
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Preserved frame/media semantics re-run (gcc,
`build/w38-runtime-build/preserved-gcc-uermry`):
`test-cine-frame-copy{,-sanitize}` → `cine frame copy: PASS (208 checks;
exact pixels, guards, rejected-write preservation)` twice.

## Explicit no-aggregate claim

No full aggregate was started, collected or extended this wave:
w38-exit-propagation actively owns `runtime/src/cpu.c`, `dispatch.c`,
`kernel32_process_adapters.c` (+headers) — w38-runtime-review's
`final-drift.json` already recorded drift in exactly those six files — so
the current whole tree is **not** claimed green. The latest frozen
aggregate remains `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(117 PASS / 0 FAIL / 4 INCOMPLETE); nothing in it was re-run or rehashed.
Exact pending aggregate: wave-36 cine-frame lanes + this wave's four
runtime lanes join the next aggregate (defaults 67 → 71 targets ⇒ 145
rows including apple-core ×2 and repo-guard), measured with everything
that drifted after 19:33Z once the core-exit mutation settles.

## READY TO COMMIT

Files (all complete and green):
- `Makefile`
- `tools/check_all.sh`
- `docs/BUILD.md`
- `docs/fleet/FLEET_STATUS.md`
- `docs/fleet/status/w38-runtime-build.md`
- `docs/fleet/outbox/w38-runtime-build.md`

Commit-ordering dependency (for root / w38-commit-dependencies): the new
lanes reference the still-**untracked** w37/w38-review files
`platform/host/game_runtime.{c,h}`, `tests/astra_wave33/`,
`tests/astra_wave38/runtime_retirement_review.c` (plus their docs/status);
those must land in the same or an earlier commit or the registered lanes
reference absent files.

Orchestrator verify commands:

```sh
out=$(mktemp -d build/w38-runtime-build/verify-XXXXXX)
nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
  test-game-runtime-prepare test-game-runtime-prepare-sanitize \
  test-runtime-retirement-review test-runtime-retirement-review-sanitize
nice -n 10 python3 tools/repo_guard.py tree
python3 tools/check_test_registration.py --candidate \
  tests/astra_wave33/game_runtime_prepare_test.c --candidate \
  tests/astra_wave38/runtime_retirement_review.c
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
nice -n 10 python3 tools/check_doc_links.py --root .
```

Non-claims: the lanes prove the real prepare/retire lifecycle (14 real
registrars, real thread group/join/unmap wrappers, wrapper-injected
faults) and the reviewer's join-error regression only — no boot, run/start
API, primary-thread exit boundary, cooperative exit, shutdown, live-game,
gameplay, Apple-device or whole-aggregate acceptance. Never infer game
completion from these fixture passes.

## Limits / honest state

- Lane verdicts bind to their run's frozen closure; the linked CPU/
  dispatch/process sources are being mutated by w38-exit-propagation and
  were re-verified only as of each freeze (`DRIFT []` at
  `verify-u6gs4imm`).
- The w37/w38-review fixture files are untracked; until root commits them
  the lanes cannot build from a clean checkout.
- `timeout 25` per executable is the owners' published bound; on a heavily
  loaded shared box a slow start could trip it (did not in any run here).
- No TSan lane (owners published none); no aggregate, probe or boot run.

## Next

- After w38-exit-propagation's core mutation settles: next build owner
  runs the pending frozen aggregate (exact debt documented in
  FLEET_STATUS.md wave-38 section).
- w38-frame-ci: optional CI wiring for the four new lanes (proposal in my
  outbox); my files make no CI claim.
