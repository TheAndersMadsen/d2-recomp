# Focused fixture runner (w26-test-recipes; extended w31-fixture-extension; initial-save link-set fix w33-fixture-initial-fix)

`tools/run_fleet_fixture.py` builds and runs the six completed published
standalone regressions — audio, dispatch, save-boundary, initial-save,
cine-frame-copy, cine-frame-session — from their **exact published link
sets** in a unique frozen-input output directory, with selectable compiler
and sanitizer mode. One additional allowlisted entry is **not** a
regression: `dispatch-negative-remove`, the published intentional test
double, opt-in only and cleanly labelled (see below). The tool replaces no
retained private build script: it is self-contained, Python stdlib only,
invokes only fixed argv lists (compiler, `nice`, `pkg-config`), and never
touches the Makefile, CI, canonical/boot builds or game assets.

## Fixture allowlist (exact published link sets)

Only these names are accepted; every spec below is copied verbatim from the
published verification docs of the owning agent.

| Fixture | Test (link set head) | Additional link-set sources | Includes | Link flags | Published evidence |
| --- | --- | --- | --- | --- | --- |
| `audio` | `tests/astra_wave25/audio_integration_test.c` | `runtime/src/{dsound_adapters,mixer,winshim,dispatch,cpu,pe_image,address_space}.c`, `platform/host/sdl_audio.c`, `platform/apple/apple_audio.c` | `-Iruntime/include -Iplatform/host -Iplatform/apple` + `pkg-config sdl3` cflags | `-Wl,--wrap=SDL_PutAudioStreamData -pthread -lm` + `pkg-config sdl3` libs; needs SDL3 | [AUDIO_INTEGRATION_GAPS.md](AUDIO_INTEGRATION_GAPS.md) |
| `dispatch` | `tests/astra_wave25/dispatch_integration_test.c` | `runtime/src/{address_space,cpu,dispatch,pe_image,winshim}.c`, `platform/host/game_session.c` | `-Iruntime/include -Iplatform/host` | `-pthread -lm` | [DISPATCH_INTEGRATION_GAPS.md](DISPATCH_INTEGRATION_GAPS.md) |
| `save-boundary` | `tests/astra_wave25/save_boundary_test.c` | `runtime/src/d2s.c`, `runtime/src/d2s_itemdb.c` | `-Iruntime/include` | — | [SAVE_BOUNDARY_RESULTS.md](SAVE_BOUNDARY_RESULTS.md) |
| `initial-save` | `tests/astra_wave24/d2s_initial_test.c` | `runtime/src/d2s.c`, `runtime/src/d2s_initial.c` (the published 3-source set of the D2S_INITIAL.md reproduction and the registered Makefile lane; `runtime/src/d2s_test.c` is NOT in this link set — it is the separate 199-check suite binary with its own `main`, and co-linking it fails with `multiple definition of 'main'`) | `-Iruntime/include` | — | [D2S_INITIAL.md](../reversing/D2S_INITIAL.md) |
| `cine-frame-copy` | `tests/astra_wave28/cine_frame_copy_test.c` | `platform/host/cine_frame_copy.c`, `runtime/src/address_space.c`; freezes `platform/host/cine_frame_copy.h` (the published runner's five inputs) | `-Iruntime/include -Iplatform/host` | — (no FFmpeg/SDL link) | [CINE_FRAME_COPY.md](CINE_FRAME_COPY.md) |
| `cine-frame-session` | `tests/astra_wave29/cine_frame_session_test.c` | `platform/host/{cine_frame_session,cine_frame_copy}.c`, `runtime/src/address_space.c`; freezes `platform/host/{cine_frame_session,cine_frame_copy}.h` | `-Iruntime/include -Iplatform/host` | — (no FFmpeg/SDL/binding link) | [CINE_FRAME_SESSION.md](CINE_FRAME_SESSION.md) |

The two cine specs are verbatim copies of the owning agents' published
portable commands (C11 `-Wall -Wextra -Werror -O1 -g`; their sanitizer
lanes add `-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer`). No decoder, playback, registration or
real-media claim attaches to running them; they exercise authored pixels
and the completed copy/session helpers only.

C11 `-O1 -g -Wall -Wextra -Werror` in every lane, in each fixture's published
flag order (`audio` additionally `-fno-strict-aliasing`). Sanitizer mode adds
each fixture's published ASan+UBSan flags; sanitizer runs set
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1`. Every compile and run is prefixed with
`nice -n 10` and bounded by a timeout (audio run 30 s for its published 3 s
SDL liveness deadline, others 120 s, compile 300 s).

## Expected-fail control: `dispatch-negative-remove` (opt-in only)

Not a regression. It recompiles the published dispatch test with the exact
variant flags of the "Negative control" section of
[DISPATCH_INTEGRATION_GAPS.md](DISPATCH_INTEGRATION_GAPS.md)
(`-DNEGATIVE_REMOVE -Wl,--wrap=d2r_dispatch_remove_image`, placed after the
includes exactly as in the owning agent's frozen verification): only image
removal becomes a successful no-op, so the first post-removal assertion must
reject the stale binding **while the image and arena are still alive**. The
runner requires the full published outcome — run exit 1 **and** the literal
`FAIL line 99: traps == (pop < 0 ? 1u : 0u)` line — and then reports
`EXPECTED_FAIL`, counted separately: never a pass of production code, never
a failure, never affecting the invocation exit code. Any other outcome is a
plain `FAIL` (`control-passed` when it exits 0, i.e. the control did not
trip). It is excluded from the default fixture set and from the default
all-fixtures run; it runs only on explicit `--fixture dispatch-negative-remove`.
This is the owning agent's intentional test double, not a claim that
production removal fails. Only its published plain lane is defined here;
no sanitizer combination of the control is published evidence.

## Usage

```sh
python3 tools/run_fleet_fixture.py --list                     # show the allowlist (control labelled)
python3 tools/run_fleet_fixture.py --fixture save-boundary    # one low-cost lane (gcc, plain)
python3 tools/run_fleet_fixture.py --fixture dispatch --cc clang --sanitize asan-ubsan
python3 tools/run_fleet_fixture.py --fixture cine-frame-copy --cc gcc --sanitize asan-ubsan
python3 tools/run_fleet_fixture.py --fixture dispatch-negative-remove  # opt-in expected-fail control
python3 tools/run_fleet_fixture.py                            # all six regressions, gcc, plain
```

`--cc` may be repeated (compilers run strictly sequentially — one nice10
compiler at a time); `--fixture` may be repeated; `--out DIR` (default
`build/w26-test-recipes`) receives a unique timestamped run directory per
invocation. The expected-fail control never runs by default.

## What each run guarantees

- **Frozen inputs**: the fixture's sources/headers are copied once into
  `<run>/source/`, all SHA-256 recorded in `inputs-sha256.json`; compilation
  happens only against the snapshot, and post-run `drift` reports whether the
  live files changed since the freeze.
- **Unique outputs**: one `mktemp` run directory per invocation under the
  output parent — concurrent agents can never race on shared artifacts.
- **Distinct classifications**: `PASS` (exit 0), `FAIL` with the failing
  stage (`compile` / `run` / `run-timeout` / `control-passed`) and captured
  log tail (exit 1), versus `DEPENDENCY_MISSING` (compiler/`nice`/
  `pkg-config`/SDL3 absent) and `MISSING_SOURCES` (worktree state), which
  never masquerade as test failures (exit 2). Failures are never retried or
  swallowed. The opt-in negative control reports `EXPECTED_FAIL` when — and
  only when — it fails exactly as published (exit 0 for the invocation);
  that label is counted separately and is neither a pass nor a failure.
- Bounded scope: builds exactly the published link set of the selected
  fixtures; no aggregate, no suite repeats, no canonical/boot/game build.

## Executed verification

### initial-save link-set fix (2026-10-07, w33-fixture-initial-fix)

The terminal w29 build owner reported (`docs/fleet/outbox/privatebuild.md`,
"TO w26-test-recipes") that this spec co-linked `runtime/src/d2s_test.c`
with `tests/astra_wave24/d2s_initial_test.c`; both define `main`, so the
lane could never link. Reproduced exactly with the pre-fix spec:

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture initial-save --cc gcc \
    --out build/w33-fixture-initial-fix
initial-save             gcc      plain       FAIL (compile, exit=1)
.../20261007T194911Z-ri_vuz4v/source/runtime/src/d2s_test.c:1330: multiple definition of `main';
.../20261007T194911Z-ri_vuz4v/source/tests/astra_wave24/d2s_initial_test.c:55: first defined here
RESULT 0 passed, 0 expected-fail, 1 failed, 0 not run (dependency/source)
```

Fixed to the published 3-source link set (the D2S_INITIAL.md reproduction
command; the same set as the registered Makefile lane `test-d2s-initial`):
`d2s.c` + `d2s_initial.c` + `d2s_initial_test.c`. `d2s_test.c` remains the
separate 199-check suite binary of the w24 frozen verify run — it was never
part of the published single-command lane. Synthetic regression pins added
(exact initial-save link set; no spec may co-link a `*_test.c`), suite now
31 tests; every prior pin — including the cine link sets and the full
EXPECTED_FAIL control classification — kept green:

```text
$ nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py
Ran 31 tests in 2.039s
OK
```

Real lanes after the fix (unique frozen run dirs, drift `[]`, the published
oracle line reproduced on every lane):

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

The compile argv keeps the published flag order, e.g. plain:
`nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include
-o <run>/bin-gcc-plain tests/astra_wave24/d2s_initial_test.c
runtime/src/d2s.c runtime/src/d2s_initial.c` (sanitizer lane inserts
`-fsanitize=address,undefined -fno-omit-frame-pointer` after the cflags).

### w31 evidence (2026-10-07, w31-fixture-extension)

Synthetic planning/command tests (authored temp fixtures only; the same
suite covers the allowlist split, verbatim cine link sets, control variant
flag order, EXPECTED_FAIL vs FAIL classification, and control aggregation):

```text
$ nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py
Ran 29 tests in 1.831s
OK
```

One low-cost real cine sanitizer lane (single nice10 compiler, unique frozen
run dir under build/w31-fixture-extension; exact command and output):

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture cine-frame-copy \
    --cc gcc --sanitize asan-ubsan --out build/w31-fixture-extension
RUN build/w31-fixture-extension/20261007T193540Z-kz5ac0jx
cine-frame-copy        gcc      asan-ubsan  PASS
RESULT 1 passed, 0 expected-fail, 0 failed, 0 not run (dependency/source); .../results.json
```

Its run log reproduced the published oracle line exactly:
`cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write
preservation)`; compile 0.51 s, run 0.01 s, drift `[]`, snapshot hashed all
inputs incl. `platform/host/cine_frame_copy.h` and the runtime headers.

The new negative-control mode, verified against its published expectation:

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture dispatch-negative-remove \
    --cc gcc --out build/w31-fixture-extension
RUN build/w31-fixture-extension/20261007T193551Z-8zx_7u9i
dispatch-negative-remove gcc    plain       EXPECTED_FAIL (expected-fail control, as published)
RESULT 0 passed, 1 expected-fail, 0 failed, 0 not run (dependency/source); .../results.json
```

Its run log ends with the published oracle line exactly:
`FAIL line 99: traps == (pop < 0 ? 1u : 0u)`; `results.json` records
`EXPECTED_FAIL`, exit 1, and the expected-outcome string; invocation exit 0.
`nice -n 10 python3 tools/repo_guard.py tree`: clean (0 violations);
`python3 tools/check_doc_links.py --root .`: clean (0 broken).

### Prior wave evidence (2026-10-07, w26-test-recipes)

One low-cost real selected lane (exact command and output):

```text
$ nice -n 10 python3 tools/run_fleet_fixture.py --fixture save-boundary --cc gcc
RUN build/w26-test-recipes/20261007T190536Z-5kslx5k2
save-boundary      gcc      plain       PASS
RESULT 1 passed, 0 failed, 0 not run (dependency/source); .../results.json
```

Its run log reproduced the published oracle line exactly:
`save_boundary: 1024 bytes, 259 body prefixes, 1728 parses, 1643 partial
failures cleaned, 6126 checks, 0 failures`; the compile log is byte-for-byte
the published recipe (`nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -g -O1
-Iruntime/include -o <run>/bin-gcc-plain tests/astra_wave25/save_boundary_test.c
runtime/src/d2s.c runtime/src/d2s_itemdb.c`); drift `[]`. A bogus-compiler
invocation printed `DEPENDENCY_MISSING (compiler not found: ...)` and exited 2
without compiling. (Re-confirmed this wave: `--fixture save-boundary --cc gcc
--out build/w31-fixture-extension` → PASS, drift `[]`.)

## Limits

- w31 ran exactly two real published lanes per the task bound (cine-frame-copy
  gcc asan-ubsan; dispatch-negative-remove gcc plain), both reproducing their
  published oracle output verbatim. `cine-frame-session` is allowlisted and
  unit-tested but was not executed here; reviewers can run it with
  `--fixture cine-frame-session --cc gcc`. The audio lane needs SDL3
  development files via `pkg-config` (absent → `DEPENDENCY_MISSING`, not a
  test failure). No Apple linker/SDK claim.
- The runner's sanitizer env (`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`,
  `UBSAN_OPTIONS=halt_on_error=1`) is the dispatch-verification env and is at
  least as strict as each cine doc's published sanitizer env
  (`detect_leaks=1`); a PASS under it implies the published lane's PASS.
- No sanitizer combination of `dispatch-negative-remove` is published
  evidence; the published control is the plain gcc lane only.
- w33 additionally executed the fixed initial-save lane on both compilers
  (gcc + clang plain; gcc asan-ubsan), reproducing the published 5897-check
  oracle each time. Not yet executed by any real run recorded in this doc:
  audio (needs SDL3 dev files via `pkg-config` — absent →
  `DEPENDENCY_MISSING`, not a test failure), dispatch, and
  `cine-frame-session` (allowlisted and unit-tested; reviewers can run it
  with `--fixture cine-frame-session --cc gcc`). Every lane can be rerun
  with the commands above; failure output is never retried or swallowed.
- Not registered as a Makefile/CI lane — that decision belongs to the active
  build owner (w29 build register); proposed in
  `docs/fleet/outbox/w31-fixture-extension.md`.
- Passing these focused regressions is evidence for the six published
  boundaries only; no whole-game, boot, hardware-audio, Apple-device,
  gameplay, full-save, real-decoder, presentation or colorimetry acceptance
  claim follows from any run of this tool. The cine fixtures exercise
  authored pixels against the completed helpers only.
