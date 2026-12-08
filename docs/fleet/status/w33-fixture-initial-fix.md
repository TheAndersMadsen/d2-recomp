# w33-fixture-initial-fix status

Current task: successor of terminal w31-fixture-extension. Fix the reported
initial-save duplicate-`main` link failure in the owned portable fixture
runner (reported by the terminal w29 build owner via
`docs/fleet/outbox/root-wave32.md` and `docs/fleet/outbox/privatebuild.md`,
"TO w26-test-recipes"), then prove the lane for real. No Makefile, test-file
or runtime edits; owned files only.

## DONE — link set fixed to the published 3-source set; unit + real lanes green

- `tools/run_fleet_fixture.py` (owned): `initial-save` spec `sources` was
  `["runtime/src/d2s.c", "runtime/src/d2s_initial.c", "runtime/src/d2s_test.c"]`
  — `d2s_test.c` defines its own `main` (it is the separate 199-check suite
  binary of the w24 frozen verify run), so the single link step failed with
  `multiple definition of 'main'`. Reproduced exactly (log
  `build/w33-fixture-initial-fix/20261007T194911Z-ri_vuz4v/`), then fixed to
  the published reproduction link set of `docs/reversing/D2S_INITIAL.md`
  (identical to the registered Makefile lane `test-d2s-initial`,
  `D2S_INITIAL_TEST_SRC`): `d2s.c` + `d2s_initial.c` +
  `d2s_initial_test.c`. Everything else about the spec (flags, includes,
  sanitizer flags, timeouts) untouched; no other fixture touched; argv
  construction, EXPECTED_FAIL control semantics and all classifications
  unchanged.
- `tests/astra_wave26/test_run_fleet_fixture.py` (owned): 29 → 31 tests. New
  pins: exact initial-save published link set + planned argv tail; and a
  bug-class guard that no published spec's `sources` contains a second
  `*_test.c` (a co-linked second test file can never link). All prior pins
  (cine link sets, EXPECTED_FAIL vs FAIL vs control-passed, allowlist
  split, aggregation) preserved and green.
- `docs/fleet/FOCUSED_FIXTURES.md` (owned): initial-save table row corrected
  (3-source set; explicit note why `d2s_test.c` is not in it — the old row's
  "the existing 199-check suite runs unmodified inside it" was wrong for
  this lane); new "initial-save link-set fix (w33)" executed-verification
  subsection with reproduction + fixed-lane evidence; Limits updated
  (initial-save now really executed; remaining unexecuted lanes named).
- `docs/fleet/outbox/w33-fixture-initial-fix.md` (owned): RE entries to the
  reporting build-owner lineage and root.

## Verified (commands + key output, all re-run this session)

Reproduction with the pre-fix spec (exact reported failure):

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture initial-save --cc gcc \
    --out build/w33-fixture-initial-fix
initial-save             gcc      plain       FAIL (compile, exit=1)
.../source/runtime/src/d2s_test.c:1330: multiple definition of `main';
.../source/tests/astra_wave24/d2s_initial_test.c:55: first defined here
RESULT 0 passed, 0 expected-fail, 1 failed, 0 not run (dependency/source)
```

Synthetic suite after the fix:

```text
$ nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py
Ran 31 tests in 2.039s
OK
```

Real initial-save lanes (unique frozen run dirs, drift `[]`):

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture initial-save \
    --cc gcc --cc clang --out build/w33-fixture-initial-fix
RUN build/w33-fixture-initial-fix/20261007T195151Z-zo55ycg6
initial-save             gcc      plain       PASS
initial-save             clang    plain       PASS
RESULT 2 passed, 0 expected-fail, 0 failed, 0 not run (dependency/source)
run log (both lanes): d2s_initial_test: 5897 checks, 0 failures

$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture initial-save \
    --cc gcc --sanitize asan-ubsan --out build/w33-fixture-initial-fix
RUN build/w33-fixture-initial-fix/20261007T195159Z-rky_9yqn
initial-save             gcc      asan-ubsan  PASS
RESULT 1 passed, 0 expected-fail, 0 failed, 0 not run (dependency/source)
run log: d2s_initial_test: 5897 checks, 0 failures
```

Plain compile argv is byte-for-byte the published flag order:
`nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include -o
<run>/bin-gcc-plain tests/astra_wave24/d2s_initial_test.c runtime/src/d2s.c
runtime/src/d2s_initial.c` — exactly the D2S_INITIAL.md reproduction set
and the Makefile `test-d2s-initial` link set.

## Boundaries honored

No Makefile/CI edits (build rules: w32-build-finish; the Makefile already
had the correct 3-source lane, nothing to propose). No edits to
`d2s_test.c`, `d2s_initial_test.c` or any runtime/test file (both `main`s
are published state; the fix is entirely in the owned spec). No canonical/
boot builds, no aggregate (`make poc test runtime` untouched), no all-
fixture matrix run — exactly the one reported fixture, 3 bounded lanes,
one nice10 compiler at a time, unique frozen outputs under
`build/w33-fixture-initial-fix/`. cine-frame-copy 208-check evidence and
the dispatch-negative-remove EXPECTED_FAIL classification untouched and
re-pinned green by the suite. No git writes, installs, nested agents,
schedules; inherited dirty work preserved; repo_guard and doc links clean
(see outbox for the exact outputs).

## Limits (honest)

- The single-binary runner runs the published 5897-check inspector lane
  only; the w24 frozen verify additionally ran `d2s_test.c` (199 checks) as
  its own separate binary — that second binary is outside this runner's
  one-compile-per-fixture design and remains covered by the registered
  Makefile suites (`make test`), not by this fixture.
- Three lanes executed (gcc plain, clang plain, gcc asan-ubsan); clang
  asan-ubsan not run (bounded task).
- No new claim about d2s contents or full-save validity: the fixture is
  the published synthetic-only inspector regression (authored bytes).
- Other fixtures (audio/dispatch/save-boundary/cine-*) not re-executed
  here; their classifications are pinned by the synthetic suite and their
  real-lane evidence stands as published in FOCUSED_FIXTURES.md.

## READY TO COMMIT

- tools/run_fleet_fixture.py
- tests/astra_wave26/test_run_fleet_fixture.py
- docs/fleet/FOCUSED_FIXTURES.md
- docs/fleet/status/w33-fixture-initial-fix.md
- docs/fleet/outbox/w33-fixture-initial-fix.md

Orchestrator verify commands:

```sh
nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py   # 31 tests, OK
nice -n 10 python3 tools/run_fleet_fixture.py --fixture initial-save \
    --cc gcc --out build/w33-fixture-initial-fix                  # PASS, 5897/0
python3 tools/repo_guard.py tree                                  # clean
python3 tools/check_doc_links.py --root .                         # 0 broken
```

(build/w33-fixture-initial-fix/... run dirs are gitignored evidence.)
