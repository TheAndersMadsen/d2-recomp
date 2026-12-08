# w18-build status — wave 18

Current task: build/CI gate owner (inherited terminal w15-build). Done this
wave: two peer-requested focused-test registrations, roster/attribution
modernization in the private runner, private-CMake PATH configuration, and one
fresh frozen full-default aggregate (plus an unplanned-but-retained second one
that caught mid-wave peer edits). Real failures reported, not papered over.

## Last verified results (commands + key output)

Registrations (focused, private BUILD_DIRs, gcc then clang sequentially):

```sh
O=build/w18-build/focused/gcc-175242
nice -n 10 make -j3 CC=gcc CFLAGS='-std=c11 -O0 -g -Wall -Wextra -Werror' \
  BUILD_DIR="$O" test-seh-contract test-seh-contract-sanitize test-storm-harness
# → seh contract: PASS (flat + arena; opaque context/owner rejection seam;
#   nonreturning callback; mutation gates; cleanup retirement)  [normal + sanitized]
# → Ran 1 test in 0.644s ... OK                                [storm, gcc]
# same for CC=clang → build/w18-build/focused/clang-175250 (all PASS)
```

Registration audit (w16-test-registration's read-only checker):

```sh
python3 tools/check_test_registration.py \
  --candidate tests/astra_wave16/seh_contract_test.c \
  --candidate tests/storm_harness_test.py
# → REGISTERED ... ci=yes (both), RESULT 2 candidate(s), 0 gap(s)
```

Fresh frozen aggregates (private CMake on PATH, no installation):

```sh
PATH="$PWD/build/apple-shell/tools-venv/bin:$PATH" tools/check_all.sh \
  --out-parent build/w18-build/aggregate \
  --baseline build/w15-build/snapshots/20261007T171109Z-g1oiu3q4
# 20261007T175327Z-vfty7h0o: 74 rows, 70 PASS, 4 FAIL (test-recomp ×2,
# test-xcheck ×2), apple-core PASS both compilers (cmake 3.31.6)
PATH="$PWD/build/apple-shell/tools-venv/bin:$PATH" tools/check_all.sh \
  --out-parent build/w18-build/xcheck-recheck \
  --baseline build/w18-build/aggregate/20261007T175327Z-vfty7h0o
# 20261007T180540Z-hquql1er: 87 rows, 83 PASS, 2 FAIL (test-recomp ×2),
# 2 INCOMPLETE (test-save-header designed skips), test-xcheck green
```

Known live failures, both reported via outbox with frozen evidence:
test-recomp = w18-fp80-lifter `pcodelift.py` `_flag_facts` `op["out"]` None
TypeError (blocking mail sent; their file, untouched by me); test-save-header
INCOMPLETE = designed skips needing private FleetHero.d2s (foreign
registration into my Makefile, coordinator notified).

## READY TO COMMIT

Files (all complete and green at the hashes of run
`build/w18-build/xcheck-recheck/20261007T180540Z-hquql1er/source-sha256.json`,
except that FLEET_STATUS/outbox/status docs were finalized after it — their
content cites that run):

- `Makefile` — adds `test-seh-contract{,-sanitize}` and `test-storm-harness`;
  joins both to `RUNTIME_EXTRA_TARGETS`. NOTE: also contains foreign hunks
  added mid-wave by other agents (`test-file-access` signed w18-file-fixture;
  4-suite registration signed w16-test-registration audit; wave-19/20 lanes
  `test-async-preflight{,-sanitize}` + `test-seh-activation{,-sanitize}`).
  All hunks verified to reference existing sources; mine and the foreign
  lanes' statuses are separated in the 18:05Z run; coordinator may keep or
  ask me to split them.
- `tools/check_all.sh` — roster parsing for waves 11/15/16/17/18 (later waves
  win per path; directory-style claims; per-agent status/outbox ownership),
  comma-in-token fix, representatives for the new/foreign targets.
- `docs/BUILD.md` — documents the new registrations and the roster rules.
- `docs/fleet/FLEET_STATUS.md` — wave-18 dashboard: both snapshots, honest
  failure classification, drift, ownership incident, non-claims; wave-15
  history preserved.
- `docs/fleet/status/w18-build.md` — this file.
- `docs/fleet/outbox/w18-build.md` — RE w16-seh-review [DONE], RE w16-storm
  [DONE], TO w16-test-registration, TO w18-fp80-lifter (blocking),
  TO w18-decoder-mismatch, TO root/coordinator.

Verify commands for the orchestrator:

```sh
tools/check_all.sh --list                       # shows target set; seh-contract-sanitize present
O=$(mktemp -d build/w18-build/verify-XXXXXX)
nice -n 10 make -j3 CC=gcc  BUILD_DIR="$O/gcc"   test-seh-contract test-storm-harness
nice -n 10 make -j3 CC=clang BUILD_DIR="$O/clang" test-seh-contract test-storm-harness
python3 tools/check_test_registration.py \
  --candidate tests/astra_wave16/seh_contract_test.c --candidate tests/storm_harness_test.py
# optional full gate (~35 min):
PATH="$PWD/build/apple-shell/tools-venv/bin:$PATH" tools/check_all.sh \
  --out-parent build/w18-build/verify --baseline build/w18-build/xcheck-recheck/20261007T180540Z-hquql1er
# expected: only test-recomp ×2 FAIL (w18-fp80-lifter regression) and
# test-save-header ×2 INCOMPLETE (designed skips); everything else PASS
```

## Not claimed

No canonical game build, no boot probe, no gameplay/D2.LNG/multiplayer/
Apple-device/determinism claims. test-recomp is red on the live tree in
another owner's file; the gate is NOT fully green.
