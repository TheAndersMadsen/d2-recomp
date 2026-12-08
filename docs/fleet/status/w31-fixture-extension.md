# w31-fixture-extension status

Current task: extend the terminal w26 allowlisted portable fixture runner
with the completed cine-frame-copy and cine-frame-session published link
sets, plus a cleanly-labelled opt-in expected-fail dispatch removal mode
(wave-31 roster; successor to terminal w26-test-recipes).

## DONE — runner extended, tests green, one cine sanitizer lane + control lane verified

- `tools/run_fleet_fixture.py` (owned): allowlist extended 4 → 6 published
  regressions plus 1 control.
  - `cine-frame-copy`: verbatim published portable command from
    [CINE_FRAME_COPY.md](../CINE_FRAME_COPY.md) — test
    `tests/astra_wave28/cine_frame_copy_test.c`, sources
    `platform/host/cine_frame_copy.c` + `runtime/src/address_space.c`,
    `-Iruntime/include -Iplatform/host`, C11
    `-Wall -Wextra -Werror -O1 -g`, no FFmpeg/SDL link; freezes
    `platform/host/cine_frame_copy.h` (the published runner's five-input
    set, runtime headers via the existing `header_dirs` snapshot).
  - `cine-frame-session`: verbatim published portable command from
    [CINE_FRAME_SESSION.md](../CINE_FRAME_SESSION.md) — test
    `tests/astra_wave29/cine_frame_session_test.c`, sources
    `platform/host/cine_frame_session.c`, `platform/host/cine_frame_copy.c`,
    `runtime/src/address_space.c`; freezes both cine headers.
  - `dispatch-negative-remove`: the published intentional test double
    ("Negative control", DISPATCH_INTEGRATION_GAPS.md). Same test and link
    set as `dispatch` plus `variant_flags`
    `-DNEGATIVE_REMOVE -Wl,--wrap=d2r_dispatch_remove_image` in the exact
    published argv position (after includes, before sources). Expected in
    full: run exit 1 AND the literal
    `FAIL line 99: traps == (pop < 0 ? 1u : 0u)` line. Tripping exactly as
    published → new `EXPECTED_FAIL` status, counted separately in the
    RESULT line, never a pass, never a failure, exit-code-neutral. Exiting
    0 or missing the marker → plain `FAIL` (`control-passed` /
    `run`). Excluded from the default fixture set and `--list`-labelled
    `[EXPECTED-FAIL control, opt-in only]`; explicit `--fixture` only.
  - Preserved unchanged: fixed argv/no shell, `nice -n 10` sequential
    single-compiler lanes, frozen SHA-256 inputs + drift, unique mktemp run
    dirs, DEPENDENCY_MISSING vs MISSING_SOURCES vs FAIL distinction,
    bounded timeouts, stdlib only, no Makefile/CI contact.
- `tests/astra_wave26/test_run_fleet_fixture.py` (owned): 19 existing tests
  kept meaningful (allowlist pins updated to the new published truth) + 10
  new: default-set exclusion of the control, verbatim cine link-set pins,
  control spec pins, control argv flag position, EXPECTED_FAIL labelling,
  control-passed FAIL, wrong-exit FAIL, missing-marker FAIL, aggregate
  neutrality of EXPECTED_FAIL, `--list` control label. All authored temp
  fixtures; the published allowlist/inputs are never mutated.
- `docs/fleet/FOCUSED_FIXTURES.md` (owned): two new table rows verbatim from
  the published docs, expected-fail control section, usage, guarantees,
  executed evidence (w31 + preserved w26 history), limits.

## Verified (commands + key output, all re-run this session)

```text
$ nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py
Ran 29 tests in 1.831s
OK
```

One low-cost real cine fixture sanitizer lane (single nice10 gcc, unique
frozen run dir):

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture cine-frame-copy \
    --cc gcc --sanitize asan-ubsan --out build/w31-fixture-extension
RUN build/w31-fixture-extension/20261007T193540Z-kz5ac0jx
cine-frame-copy        gcc      asan-ubsan  PASS
RESULT 1 passed, 0 expected-fail, 0 failed, 0 not run (dependency/source)
run log: cine frame copy: PASS (208 checks; exact pixels, guards,
         rejected-write preservation)  (exit 0, drift [])
```

The new expected-fail control mode, reproducing its published oracle:

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture dispatch-negative-remove \
    --cc gcc --out build/w31-fixture-extension
RUN build/w31-fixture-extension/20261007T193551Z-8zx_7u9i
dispatch-negative-remove gcc    plain       EXPECTED_FAIL (expected-fail control, as published)
RESULT 0 passed, 1 expected-fail, 0 failed, 0 not run (dependency/source)
run log: FAIL line 99: traps == (pop < 0 ? 1u : 0u)  (exit 1, drift [])
invocation exit 0; results.json records EXPECTED_FAIL + expected-outcome string
```

Regression lane re-check under the new output parent (w26 lane, still green):

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture save-boundary --cc gcc \
    --out build/w31-fixture-extension
RUN build/w31-fixture-extension/20261007T193421Z-pls4kiq7
save-boundary            gcc      plain       PASS   (drift [])
```

```text
$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
$ python3 tools/check_doc_links.py --root .
check_doc_links: clean — no broken repository links (0 broken)
```

## Boundaries honored

No Makefile/CI changes (active build owner w29 build-register; proposal in
own outbox). No canonical/boot builds (sole owner w30-gameplay-next
successor), no Apple CMake (w28 identity repair), no decoder files
(w31-cine-rate), no bridge module (w31-cine-bridge), no all-media/media
suite duplication — this runner never aggregates or re-runs other owners'
lanes, it only adds the two cine published link sets as opt-in fixtures.
No git writes, installs, nested agents, schedules. Inherited dirty work
preserved (only the three owned files + own status/outbox touched; build/
evidence dirs are gitignored). One compiler at a time; heavy work
`nice -n 10`; unique frozen outputs per run.

## Limits (honest)

- Exactly one real cine sanitizer lane executed per the task bound
  (cine-frame-copy gcc asan-ubsan). `cine-frame-session` is allowlisted and
  unit-tested but not executed this session:
  `--fixture cine-frame-session --cc gcc`.
- The runner's sanitizer env is the stricter dispatch-verification env
  (`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`,
  `UBSAN_OPTIONS=halt_on_error=1`); a PASS under it implies the cine docs'
  published `detect_leaks=1` env, but it is not byte-identical to it.
- No sanitizer combination of the negative control is published evidence;
  only its plain gcc lane is defined here.
- EXPECTED_FAIL for the control proves the stale-binding assertion still
  trips as published; it is not a pass of production dispatch removal and
  not a runtime defect claim (owning doc: intentional test double).
- No whole-game, boot, gameplay, real-decoder, presentation, colorimetry,
  Apple-device or full-save acceptance claim follows from any run of this
  tool.

## READY TO COMMIT

- tools/run_fleet_fixture.py
- tests/astra_wave26/test_run_fleet_fixture.py
- docs/fleet/FOCUSED_FIXTURES.md
- docs/fleet/status/w31-fixture-extension.md
- docs/fleet/outbox/w31-fixture-extension.md

(build/w31-fixture-extension/... run dirs are gitignored evidence.)
