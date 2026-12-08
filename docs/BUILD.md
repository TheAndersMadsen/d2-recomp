# Build and test

The runtime and native host are C11. The static lifter emits portable C from
locally owned game input. Generated code, archives, extracted assets, and probe
outputs belong under ignored `build/` or `priv/`. Never check them in.

## Fleet verification

From the repository root:

```sh
tools/check_all.sh
```

This runs the synthetic suite with **gcc and clang**, C11,
`-Wall -Wextra -Werror`, ASan/UBSan targets, Apple portable CMake checks, and the
repository guard. It continues after a failed target, prints the result and
owner, and exits nonzero if any target fails or has incomplete unittest
coverage. `--list` prints the selected targets and external-data exclusions.

Each invocation creates `build/build-steward-wave11/<timestamp>-<unique>/`
(override with `--out-parent`; wave-10 runs remain under
`build/build-steward/`) with:

- Separate source copies and build directories for each compiler. Legacy Python
  helpers that write `build/` remain confined to their copy.
- One log per compiler/target, with its exact command and working directory.
- `summary.tsv`, `results.json`, source hashes, and copied-fixture hashes.
  Results are updated after each target; runtime module outcomes are also in JSON.
- A hash-drift report against the newest earlier run (or `--baseline DIR`):
  `drift.json` plus `DRIFT` console lines count changed/added/removed sources
  and flag any changed copied fixture, so silent dependency drift between two
  runs is visible. Drift is informational; it never flips a target's status.
- Ownership derived from the current wave rosters
  (`docs/FLEET_WAVE11.md` plus `docs/FLEET_WAVE15.md`–`FLEET_WAVE42.md`;
  later waves supersede earlier claims on the same path, and each rostered
  agent also owns its `docs/fleet/status/<agent>.md` and
  `docs/fleet/outbox/<agent>.md`; the wave-10 table remains supported as a
  last-resort fallback), including diagnostic source paths and `EXCEPT`
  carve-outs. Unassigned files are labeled `orchestrator/unassigned`.
- Self-matrixing targets (currently `test-cooperative-exit`) compile and
  run every supported compiler inside one invocation, so the default suite
  executes each exactly once — on the first CC pass — instead of once per
  compiler; explicit `--target` requests follow the same rule.

The runner uses `nice -n 10`, runs compiler lanes sequentially, and limits make
and CMake to three jobs. Concurrent runner invocations use independent paths.
Snapshots include current uncommitted sources; their hashes identify what was
actually tested. A snapshot is not an atomic view of the whole fleet: rerun
if an owner changes a dependency while the snapshot is being copied.

Optional switches:

```sh
tools/check_all.sh --cc clang --target runtime --target host
tools/check_all.sh --no-sanitize --jobs 2
tools/check_all.sh --cmake "$PWD/build/apple-shell/tools-venv/bin/cmake"
tools/check_all.sh --baseline build/build-steward-wave11/<earlier-run>
tools/check_all.sh --probe
```

`--target` and `--cc` are repeatable. Explicit targets replace the default suite;
Apple CMake runs automatically only for the default suite. The guard always
runs. `--timeout` bounds each target and kills its whole process group on timeout.
The default is 900 seconds. No dependencies are installed by this script.

## Dependencies

Core tests need Python 3, GNU make, gcc/clang, pthreads, zlib and bzip2 development
headers/libraries. Host tests also need `pkg-config` and SDL3. Cinematic tests
need FFmpeg development packages for `libavformat`, `libavcodec`, `libavutil`,
`libswscale`, and `libswresample`. Dependency discovery is lazy: core make
commands do not query SDL3 or FFmpeg unless a host/cinematic recipe needs them.

```sh
gcc --version
clang --version
pkg-config --modversion sdl3 libavformat libavcodec libavutil libswscale libswresample
```

The synthetic `test-xcheck` oracle additionally needs SDL2 development files and
the local MIT AbyssEngine clone at `reference/prior-art/abyss/AbyssEngine`. The
runner copies its `src/` and license into the private snapshot. Missing oracle
sources/dependencies fail that target; no downloads or private-data checks run
implicitly. `test-net` and `test-portability` use synthetic Python fixtures.

Apple portable checks need CMake 3.24+ and CTest. Set `CMAKE` or pass `--cmake`
for a private installation; CTest is taken from the same directory. The existing
`build/venv/bin/python` is used when present so installed development-only
Unicorn bindings remain available. Missing required tools produce failures.

Some older tests need generated authored fixtures: `build/fib.exe`,
`build/fib_pcode.json`, and
`build/glm-wave1/abi_contracts/verified_contracts.json`. The runner copies and
hashes these when present. Missing fixtures are not replaced with fabricated
successes. The fib export needs the development Ghidra workflow documented in
[PIPELINE.md](reversing/PIPELINE.md). Unicorn and Ghidra are test/development tools;
they are not part of the shipped native runtime.

## Individual builds

Outside a concurrent fleet, the ordinary aggregate is:

```sh
nice -n 10 make -j3 poc test runtime host
```

For isolated C-only tests, choose a fresh output directory per compiler/run:

```sh
build_run=$(mktemp -d "$PWD/build/build-steward/manual-XXXXXX")
nice -n 10 make -j3 runtime host CC=clang BUILD_DIR="$build_run" \
  CFLAGS='-std=c11 -O0 -g -Wall -Wextra -Werror'
```

Create `build/build-steward` first if absent. `BUILD_DIR` covers Makefile and
host.mk outputs. It does not relocate every legacy Python helper; use
`check_all.sh` for concurrent `poc`, `test`, and compiler/lifter suites. Use a
fresh directory after changing compiler or flags; Make does not encode those
settings into binary timestamps. Do not run `make clean` in the shared fleet.

`runtime` builds and runs every `runtime/src/*_test.c`, plus adapter/thread
regressions. It keeps checking independent modules after a compile or execution
failure, then returns failure. Generic tests link the matching implementation,
`address_space.c`, and `DEPS_<module>` / `LDLIBS_<module>` from Makefile.
Dependencies on runtime headers trigger rebuilds. New tests must compile before
being moved into `runtime/src/`.

Multi-member group targets (`all`, `test`, `host`, `cine`, and the
`test-kernel32-{text,sync,files}`, `test-sockets`, `test-fp80`,
`test-memory-lifecycle` groups) recurse with `make -k`, so a failing member
cannot hide its siblings' results; the aggregate still exits nonzero after
everything ran. `BUILD_DIR` is exported and also propagates when set on the
command line, so private output directories survive the recursion.

Wave-18 peer-requested registrations (build owner):

- `test-file-access` runs
  `tests/astra_wave17/file_access_test.c` (w17-file-preflight's corrected
  invalid-buffer/protected-page expectations; argv[1] is a per-target fixture
  dir under `$(BUILD_DIR)` so concurrent runs cannot race). It is a
  `RUNTIME_EXTRA_TARGETS` member, so `make runtime` executes it on every
  per-compiler lane; `test-file-access-sanitize` is the standalone ASan/UBSan
  aggregate lane with the same fixture-dir isolation.
- `test-save-header`, `test-drlg-harness`, `test-doc-links`, and
  `test-mapview` register the four previously manual-only peer suites with
  their owner-published commands as standalone aggregate lanes (synthetic or
  per-run outputs only; no network, no game inputs). `test-drlg-harness` keeps
  the suite's required `PYTHONDONTWRITEBYTECODE=1`.

Wave-20/21 peer-requested registrations (build owner), each with a sanitizer
twin matching the owner's published ASan/UBSan evidence:

- `test-async-preflight` runs `tests/astra_wave19/async_preflight_test.c`
  linked with exactly `runtime/src/winshim.c` + `runtime/src/address_space.c`,
  `-pthread` (the fixture defines its own unused `d2r_thread_entry_hook`), at
  C11 `-O1 -Wall -Wextra -Werror` (w19-async-preflight's submission-time
  writable-destination preflight regression: 320 checks, 0 failures).
- `test-seh-activation` runs `tests/astra_wave20/seh_activation_test.c` linked
  with only `runtime/src/seh_activation.c` and `-Iruntime/include` — no
  `seh.c`/`cpu.c`/game artifacts (w20-seh-activation's opt-in ownership-token
  bookkeeping: CPU/registry identity, nested/recursive generations, bounds,
  leave/invalidate, exhaustion; no control transfer).

Both suites are standalone aggregate lanes (not `RUNTIME_EXTRA_TARGETS`), so
`check_all.sh` attributes each to the current-roster owner of its fixture.
`check_all.sh` ownership parsing now reads the wave-19/20/21/22 rosters in
addition to 11/15/16/17/18 (newest wave wins per path), so diagnostic
attribution reflects the active fleet instead of reporting
`orchestrator/unassigned` for everything added after wave 18. Registration
audit at the wave-21 freeze: `0 gap(s)`.

Wave-22/23 peer-requested registrations (build owner: w21-aggregate's
successor w25-build-lanes), each following the exact owner-published request
and link set:

- `test-async-source` runs `tests/astra_wave22/async_source_test.c` (the
  w22-async-source write-source readability-preflight regression) linked with
  exactly `runtime/src/winshim.c` + `runtime/src/address_space.c`, `-pthread`
  (owner command: C11 `-O1 -Wall -Wextra -Werror -Iruntime/include … -pthread`;
  522 checks, 0 failures; an optional `-DD2R_ASYNC_SOURCE_FAULT_TESTS` +
  `--wrap=malloc/calloc` allocation variant reports 531 checks but is not part
  of the lane). It proves the submission-time nonempty-write-source
  `D2R_PROT_READ` preflight only — not OVERLAPPED permission/lifetime
  validation, pending revalidation or full IOCP parity (see
  [adapters/IOCP.md](reversing/adapters/IOCP.md)).
- `test-seh-recovery` runs `tests/astra_wave22/seh_recovery_test.c` (the
  w22-seh-recovery explicit host recovery-boundary proof) linked with exactly
  `runtime/src/cpu.c` + `runtime/src/address_space.c` +
  `runtime/src/seh_activation.c` and `-Iruntime/include` (owner command: C11
  `-O1 -Wall -Wextra -Werror`; consumers of `d2r/seh_activation.h` must
  rebuild — its caller-owned registry layout grew). It proves the opt-in
  mark/close/retire protocol through real CPU callback entry points; there is
  no guest resume, wrapper integration or default enablement (see
  [SEH_RECOVERY.md](reversing/SEH_RECOVERY.md)).
- `test-apple-identity` runs `PYTHONDONTWRITEBYTECODE=1 python3
  tests/test_apple_game_identity.py` (w23-apple-identity's request, exact
  proposed recipe): 30 synthetic CLI cases on per-run tempdirs, no `priv/`
  access. Build-time identity validation is not authenticity and the Apple
  launch gate stays closed (see
  [APPLE_IDENTITY_VALIDATION.md](fleet/APPLE_IDENTITY_VALIDATION.md)).
- `tests/test_d2s_bundle.py` (w23-bundle-guard) stayed manual-only through
  wave 25: its owner published no registration request and classified it
  "standalone, needs no make target". Wave 29 registered it after
  root-registration-audit asked the build owner to resolve the curated
  MANUAL_ONLY rows with explicit lanes — see the wave-24/25/26/28
  registration section below for the exact lane semantics (its two
  real-bundle cases still skip inside frozen snapshots, preserved as
  INCOMPLETE, never PASS).

The new lanes are standalone aggregate lanes like their wave-20/21 siblings.
`check_all.sh` ownership parsing now also reads the wave-23/24/25 rosters
(including the wave-24 successor `### owner (model)` entries), so the
newest-wave owner wins per path: e.g. `address_space.c` attributes to
w24-memory-recovery, `seh_activation.h` to w23-public-cpp while
`seh_activation.c` stays w22-seh-recovery, and `platform/apple/` files
attribute to w24-apple-identity-wire. Registration audit at the wave-25
freeze still reported the two intentionally-unregistered MANUAL_ONLY rows
noted above; both were registered in wave 29 (below).

## Wave-24/25/26/28 registrations (build owner: w29-build-register)

Served the outstanding root handoffs (initial-save acceptance, dispatch
integration, registration audit, input-fix acceptance) with focused proof
per lane — one `nice -n 10` compiler at a time, unique outputs under
`build/privatebuild/focused/` — before freezing any aggregate. Each lane
uses the exact owner-published link set; sanitizer twins match the owners'
published ASan/UBSan evidence:

- `test-d2s-initial{,-sanitize}` runs
  `tests/astra_wave24/d2s_initial_test.c` linked with exactly
  `runtime/src/d2s_initial.c` + `runtime/src/d2s.c`, `-Iruntime/include`,
  C11 `-O1 -Wall -Wextra -Werror` (root-initial-save-acceptance request;
  w24-initial-save published evidence). Focused output per lane:
  `d2s_initial_test: 5897 checks, 0 failures`, both compilers plain and
  sanitized. Proves the 335-byte initial-header inspector only — no
  full-save acceptance (see
  [D2S_INITIAL.md](reversing/D2S_INITIAL.md)).
- `test-save-itemdb` replays the w20-save-integration-check driver
  `tests/astra_wave20/save_itemdb_verify.py --cc <compiler>` (the curated
  audit's runner-mediated MANUAL_ONLY row, now explicit). The driver
  self-freezes its six inputs into a unique per-run directory and asserts
  the published contract `unit 119 / integration 139 / sanitize 139 /
  baseline 199, 0 failures`; any count or drift mismatch fails the lane.
  Focused: `VERIFY: PASS` on gcc and clang (see
  [SAVE_ITEMDB_VERIFICATION.md](fleet/SAVE_ITEMDB_VERIFICATION.md)).
- `test-d2s-bundle` runs `PYTHONDONTWRITEBYTECODE=1 python3
  tests/test_d2s_bundle.py` (the second curated MANUAL_ONLY row;
  root-registration-audit asked the build owner to resolve both with
  explicit lanes). In the live tree: `Ran 29 tests … OK` (0 skips). In a
  frozen snapshot the private tree is never copied, so the two
  `RealBundleTests` cases skip → `OK (skipped=2)` → the aggregate rows are
  **INCOMPLETE by design**, preserved exactly like `test-save-header` —
  never converted to PASS (see [SAVE_POLICY_VERIFICATION.md](fleet/SAVE_POLICY_VERIFICATION.md)
  for the bundle/authenticity boundary).
- `test-dispatch-integration{,-sanitize}` runs
  `tests/astra_wave25/dispatch_integration_test.c` linked with exactly
  `runtime/src/{address_space,cpu,dispatch,pe_image,winshim}.c` +
  `platform/host/game_session.c`, `-Iruntime/include -Iplatform/host`,
  `-pthread -lm`, C11 `-O1 -Wall -Wextra -Werror`
  (root-dispatch-integration request). Focused: three host sessions,
  `sessions=3 checked_transfers=27 shim_calls=12`, both compilers plain and
  sanitized, no sanitizer diagnostics. The negative removal control
  (`-DNEGATIVE_REMOVE -Wl,--wrap=d2r_dispatch_remove_image`) is a
  focused-only proof that the stale cached thunk is rejected **before**
  image/arena release (`FAIL line 99`, run exit 1) — it must fail before
  release and is never counted as a production failure, so it is not part
  of the aggregate lane (see
  [DISPATCH_INTEGRATION_GAPS.md](fleet/DISPATCH_INTEGRATION_GAPS.md)).
- `test-game-input-path{,-sanitize}` runs the **full** (not `--core`)
  `tests/astra_wave26/game_input_path_test.c` regression linked with
  exactly `platform/host/user32_host_input.c` + `platform/host/sdl_input.c`
  + `runtime/src/user32shim.c` + `runtime/src/address_space.c`,
  `-Iruntime/include -Iplatform/host`, `pkg-config sdl3`, `-pthread`
  (outbox/w28-input-fix: "Build owner may now register full regression,
  not only --core"). Focused: `game_input_path_test: 2091 checks,
  0 failures (all contracts)` on gcc, clang and both sanitizer twins.
  Proves the scaled-SDL input bridge on synthetic windows; real-window
  capture/startup acceptance stays open (see
  [GAME_INPUT_PATH.md](fleet/GAME_INPUT_PATH.md)).

`check_all.sh` ownership parsing now also reads the
wave-26/27/28/29/30/31/32 rosters (newest wave wins per path), so the new
lanes attribute to their
fixture owners: `test-d2s-initial` → w24-initial-save,
`test-save-itemdb` → w20-save-integration-check, `test-d2s-bundle` →
w23-bundle-guard, `test-dispatch-integration` → w25-dispatch-check, and
`test-game-input-path` → w28-input-fix (its wave-28 claim supersedes
w26-input-path on the same fixture). Registration audit after the
registrations: `RESULT 12 candidate(s), 0 gap(s)`; the CI lane-contract
test passes unchanged (the new lanes are not referenced by CI — wiring
new targets into `ci.yml` belongs to the CI owner on request).

**Deliberately not registered: the Linux `session_completion_test.c`
lane.** `tests/astra_wave25/session_completion_test.c` (w25-session-check)
is verified by its owner with a *private parent CMake project* that
registers the fixture against the frozen `platform/apple` subdirectory
with shell checks enabled — there is no portable in-repo recipe, and
`platform/apple/CMakeLists.txt` is under active repair by
w28-identity-repair, so a Linux lane that configures it now would measure
mid-repair drift and collide with that owner. The combined current-memory
session acceptance also remains blocked on w26-memory-review
(root-session-acceptance: blocking "yes for combined session claim").
Revisit once the Apple CMake repair lands and w26-memory-review rules on
the combined claim; the standalone fixture stays runnable by hand per
[SESSION_COMPLETION_RESULTS.md](fleet/SESSION_COMPLETION_RESULTS.md).

## Wave-31 media lane registrations (build owner: w34-build-media-lanes)

Served the two outstanding wave-31 media registration requests (both
addressed to the build owner; inherited per FLEET_WAVE34) with focused
proof only — one `nice -n 10` compiler at a time, unique outputs under
`build/w34-build-media-lanes/20261007T200432Z-focused/` — gcc and clang,
plain + ASan/UBSan per C lane. No full aggregate was run this wave while
other owners are active; the frozen aggregate
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(117 PASS / 0 FAIL / 4 INCOMPLETE) remains the latest frozen snapshot and
the new lanes join the next one (defaults grow 59 → 63 targets, i.e. 121
→ 129 rows including apple-core ×2 and repo-guard).

- `test-cine-rate{,-sanitize}` runs
  `tests/astra_wave31/cine_rate_test.c` compiled with exactly
  `platform/host/cine_binding.c` + `runtime/src/audio_stub_adapters.c` +
  `runtime/src/winshim.c` + `runtime/src/address_space.c`,
  `-Iruntime/include -Iplatform/host`, `pkg-config` FFmpeg
  (libavformat/libavcodec/libswscale/libswresample/libavutil), `-pthread
  -lm`, C11 `-O1 -Wall -Wextra -Werror`
  (outbox/w31-cine-rate; [CINE_RATE.md](fleet/CINE_RATE.md) portable
  recipe, exact published link set). The fixture `#include`s
  `cine_ffmpeg.c` and the wave-23 `bink_lifecycle_test.c`, so those are
  prerequisites only — never linked separately (no double definition).
  The no-argument invocation is synthetic and skips real media
  (`real clock: SKIP (no private sample supplied)`): no private fixture
  is used or needed, and the real-decode variant stays the external
  data-dependent opt-in `test-cine-real-sanitize`. Focused: metadata
  structural/query + bink lifecycle + rate PASS on both compilers, plain
  and sanitized.
- `test-audio-async{,-sanitize}` builds
  `tests/astra_wave31/audio_async_lifecycle_test.c` from exactly the
  published closure: `platform/apple/{apple_session,apple_audio,
  apple_lifecycle,apple_user32_input,apple_controls}.c` +
  `platform/host/{sdl_audio,game_session,user32_host_input,sdl_input}.c`
  + `runtime/src/{dsound_adapters,mixer,winshim,dispatch,cpu,pe_image,
  address_space,user32shim,palette}.c`, `-Iruntime/include
  -Iplatform/host -Iplatform/apple`, `pkg-config sdl3`, `-pthread -lm`,
  `-fno-strict-aliasing`, C11 `-O1` (outbox/w31-audio-async;
  [AUDIO_ASYNC_LIFECYCLE.md](fleet/AUDIO_ASYNC_LIFECYCLE.md) frozen
  closure, byte-identical to live). Each lane runs the positive case
  (must exit 0: `stop PASS / natural PASS / lifecycle PASS`) and then the
  `--skip-close` **negative control**, which must exit exactly 1 and
  print `atomic_load(&p->active) == 0` — that expected-fail evidence is
  part of the lane, never a separate failing aggregate row; if the
  control ever exits 0 or loses the assertion line, the lane fails.
  `timeout 15s` per executable as published. Focused: all four runs
  (gcc/clang × plain/sanitized) reproduce the published lines.

**Live vs frozen distinction.** The audio-async closure is byte-identical
between the live tree and the owner's frozen run
`build/w31-audio-async/run-i7t_0nvr/` (38/38 inputs, 0 drift), so the
focused runs directly re-measure the published evidence. The cine-rate
closure matches `build/w31-cine-rate/verify-gvo1zijv/` on every file
**except** `platform/host/cine_binding.{c,h}` (live
`d3dc211b…`/`eee634bc…`), which FLEET_WAVE34 transferred to
w34-cine-playback-adapter and which is being edited in flight: the
focused runs prove the lane on the **live** binding bytes, while w31's
frozen verdict binds to the older binding revision. Any future lane
verdict re-binds to `source-sha256.json` at its own freeze.

**Deliberately still open (recorded, not served this round).**
`tests/astra_wave33/apple_geometry_order_test.py` (outbox/
w33-apple-geometry) and the `tools/run_fleet_fixture.py` audio,
dispatch and save-boundary lanes plus the `dispatch-negative-remove`
expected-fail control (outbox/w31-fixture-extension) remain without
Makefile lanes: each is optional, none is blocking, and the runner
remains their registration surface. Wave 36 closed the remaining two
open items below (cine-frame-copy / cine-frame-session). The
`game_runtime` module (w33-runtime-prepare, in flight) and the wave-35
thread-membership work are intentionally absent from every link set.
CI wiring for the new lanes is a proposal to the CI owner
(w35-ci-media-preflight): add targets to the aggregate invocation or a
media job; no `ci.yml` file was touched and the CI lane-contract tests
keep passing.

## Wave-36 cine-frame lane registrations (build owner: w36-build-frame-lanes)

Succeeded w34-build-media-lanes as sole build-rules owner
([FLEET_WAVE36.md](FLEET_WAVE36.md)) and registered the two
completed cine frame regressions as focused default-suite lanes from
their exact owner-published portable commands — identical link sets to
the shared runner specs (`tools/run_fleet_fixture.py`) and
[CINE_PORTABLE_RECIPE.md](fleet/CINE_PORTABLE_RECIPE.md) lanes 1/2.
Focused proof only (one `nice -n 10` compiler at a time, unique
`mktemp` output directories under `build/w36-build-frame-lanes/`); **no
full aggregate was run this wave** while w35-thread-membership keeps
editing `runtime/src/winshim.c` and other owners are in flight — the
latest frozen aggregate remains
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(117 PASS / 0 FAIL / 4 INCOMPLETE), and the new lanes join the next
one (defaults grow 63 → 67 targets ⇒ 137 rows).

- `test-cine-frame-copy{,-sanitize}` runs
  `tests/astra_wave28/cine_frame_copy_test.c` linked with exactly
  `platform/host/cine_frame_copy.c` +
  `runtime/src/address_space.c`, `-Iruntime/include -Iplatform/host`,
  no extra link flags, C11 `-O1 -Wall -Wextra -Werror` — no FFmpeg,
  SDL or pkg-config dependency ([CINE_FRAME_COPY.md](fleet/CINE_FRAME_COPY.md),
  w28-cine-copy). Focused: `cine frame copy: PASS (208 checks; exact
  pixels, guards, rejected-write preservation)` on gcc and clang, plain
  and sanitized. Proves the bounded guest pixel-copy helper on authored
  pixels only.
- `test-cine-frame-session{,-sanitize}` runs
  `tests/astra_wave29/cine_frame_session_test.c` linked with exactly
  `platform/host/cine_frame_session.c` +
  `platform/host/cine_frame_copy.c` +
  `runtime/src/address_space.c`, `-Iruntime/include -Iplatform/host`,
  no extra link flags, same C11 flags — still no FFmpeg/SDL/binding link
  ([CINE_FRAME_SESSION.md](fleet/CINE_FRAME_SESSION.md),
  w29-cine-sequence). Focused: `cine frame session: PASS (243 checks;
  authored source, sequencing, timing, copy)` on gcc and clang, plain
  and sanitized. Composes the real copy helper; proves session
  sequencing/timing/copy bookkeeping only.

Sanitizer twins add the owners' published
`-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` and run with
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
UBSAN_OPTIONS=halt_on_error=1`. Both fixtures exercise authored pixels
against the completed helpers only: no decoder, playback, guest-import
registration, real-media, boot, gameplay or whole-game claim attaches to
any lane. `check_all.sh` roster parsing now also reads the wave-33/34/
35/36 rosters, and the new lanes attribute to their fixture owners
(`test-cine-frame-copy` → w28-cine-copy, `test-cine-frame-session` →
w29-cine-sequence). Registration audit after the edits:
`RESULT 12 candidate(s), 0 gap(s)` (unchanged).

## Wave-38 runtime lane registrations (build owner: w38-runtime-build)

Succeeded w36-build-frame-lanes as sole build-rules owner
([FLEET_WAVE38.md](FLEET_WAVE38.md)) and registered the completed
w37-runtime-thread-adoption fixture as focused default-suite lanes using
the exact real link set of the owner's published frozen verifier
(`build/w37-runtime-thread-adoption/verify.py`, passing snapshot
`verify-p27adph9`; see
[GAME_RUNTIME_PREPARE.md](fleet/GAME_RUNTIME_PREPARE.md) and
`docs/fleet/status/w37-runtime-thread-adoption.md`). This closes the
wave-36 "not registered" entry for `game_runtime`. Focused proof only (one
`nice -n 10` compiler at a time, unique `mktemp` output directories under
`build/w38-runtime-build/`); **no full aggregate was run this wave** — the
w38-exit-propagation owner is actively mutating
`runtime/src/cpu.c`, `runtime/src/dispatch.c`,
`runtime/src/kernel32_process_adapters.c` and their headers, so lane
verdicts bind to each run's own frozen closure
(`build/w38-runtime-build/verify-u6gs4imm/`, `DRIFT []` including the
`Makefile` itself) and the latest frozen aggregate remains
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(117 PASS / 0 FAIL / 4 INCOMPLETE). The new lanes join the next aggregate
(defaults grow 67 → 71 targets ⇒ 145 rows).

- `test-game-runtime-prepare{,-sanitize}` runs
  `tests/astra_wave33/game_runtime_prepare_test.c` linked with exactly
  `platform/host/game_runtime.c` + the core six
  (`runtime/src/{dispatch,cpu,address_space,pe_image,winshim,user32shim}.c`)
  + **all fourteen real registrar adapters**
  (`kernel32_{memory,process,files,sync,text}_adapters.c`, `advapi`,
  `user32`, `gdi32`, `misc`, `audio_stub`, `import_gap`, `kernel32_boot`,
  `socket_stub`, `winsock`), `-Iruntime/include -Iplatform/host`,
  `-fno-strict-aliasing -pthread -lm`, C11 `-O0 -g -Wall -Wextra -Werror`
  (the owner's published flags), and the published **24 linker wraps**:
  the 14 registrar hooks (`d2r_register_kernel32_{memory,process,files,
  sync,text}`, `d2r_register_advapi/user32/gdi32/misc`, 
  `d2r_register_audio_stubs`, `d2r_register_import_gap`,
  `d2r_register_kernel32_boot`, `d2r_register_socket_stubs`,
  `d2r_register_winsock`), `d2r_register_shim{,_ordinal}`,
  `d2r_dispatch_add_image`, `d2r_registry_import`,
  `d2r_kernel32_files_set_current_directory`, `munmap`, and the four
  group/join/unmap wrappers `d2r_thread_group_begin`,
  `d2r_thread_group_end`, `pthread_join`, `d2r_mem_unmap`.
  `timeout 25` per executable as published (the fixture also raises its
  own 20-second alarm). The stderr line `d2r-user32-adapters:
  registering USER32.dll!ChangeDisplaySettingsA failed` is the expected
  injected failure inside a passing run, exactly as the owner documented.
  Focused: all six prepare/retire PASS groups on gcc and clang, plain and
  sanitized. Proves the concrete prepare/retire ownership lifecycle with
  real registrars, real thread groups and wrapper-injected faults only —
  no boot, run/start API, primary-thread exit, shutdown or gameplay claim.
- `test-runtime-retirement-review{,-sanitize}` serves the w38-runtime-review
  outbox request (optional, non-blocking): the same real sources and the
  same 24 wraps, with `tests/astra_wave38/runtime_retirement_review.c`
  replacing the w33 fixture as the single test translation unit — the
  review fixture `#include`s the w33 fixture (renamed `main`), so the w33
  fixture is **never linked twice**. Focused: the native-join-error
  retention/retry PASS on gcc and clang, plain and sanitized (matching the
  reviewer's frozen `build/w38-runtime-review/verify-0swkozg1/`). Proves
  two injected native join failures retain the group/allocations/config/
  token and one real retry joins/cleans/ends exactly once. It is an
  independent correctness review artifact, not live shutdown acceptance.

Sanitizer twins add
`-fno-omit-frame-pointer -fsanitize=address,undefined
-fno-sanitize-recover=all` (repo convention; at least as strict as the
owners' published clang ASan/UBSan runs) and run with
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`.
Both fixtures create a real thread group, a real `CreateThread` child and
real registrars; no Blizzard bytes are involved. `check_all.sh` roster
parsing now also reads the wave-37/38 rosters, and the new lanes attribute
to their fixture owners (`test-game-runtime-prepare` →
w37-runtime-thread-adoption, `test-runtime-retirement-review` →
w38-runtime-review). Registration audit after the edits:
`check_test_registration.py --candidate` on both fixtures → `REGISTERED`
with the new targets; the default curated census stays at its wave-37
published state `16 candidate(s), 4 gap(s)` (the four documented
MANUAL_ONLY rows; no new gap). CI wiring for the new lanes is a proposal
to the CI owner (w38-frame-ci); `ci.yml` was not touched and the CI
lane-contract and media-lane contract tests pass unchanged.

## Wave-40 focused registrations (build owner: w40-focused-registration)

Succeeded terminal w38-runtime-build as sole build-rules owner
([FLEET_WAVE40.md](FLEET_WAVE40.md); wave 39 had no build owner) and
registered two stable, dependency-free deliverables — no FFmpeg, SDL,
pkg-config, private fixture or game input in either closure. Focused proof
only (one `nice -n 10` compiler at a time, unique output directories under
`build/w40-focused-registration/`); **no global aggregate was run this
wave** in the runner sense: w40 USER32/CRT exit work is in root review
(w40-user32-exit ready-to-commit, w40-crt-exit pending dependency
integration), so claims bind to each run's own frozen closure. The fleet
`make poc test runtime` gate does pass at root after the w39 quiesce and
the w40 USER32 edits (below).

- `test-cooperative-exit` runs the completed w38 cooperative-exit Python
  gate `tests/astra_wave38/test_cooperative_exit.py` (owner
  w38-exit-propagation, [COOPERATIVE_EXIT.md](fleet/COOPERATIVE_EXIT.md))
  exactly once. The gate freezes its own source closure (core
  cpu/dispatch/pe_image/winshim/kernel32_process_adapters + emitter, frozen
  for independent review), then **internally compiles and runs its 12-case
  probe plus the legacy dispatch and kernel32_process lanes under gcc AND
  clang**, so running it per CC pass would duplicate an entire two-compiler
  aggregate. `tools/check_all.sh` therefore carries a `single_pass` set:
  the default suite executes the gate on the first CC pass only; explicit
  `--target` requests follow the same rule. Verified: with
  `--cc gcc --cc clang --target test-cooperative-exit` the run contains
  exactly one gate row (`PASS gcc test-cooperative-exit …
  owner=w38-exit-propagation`), 48 probe case lines, `CODEGEN_GATES PASS`,
  both legacy lanes PASS per compiler, `EVIDENCE_HASH_CHECK PASS`,
  `FROZEN_HASH_CHECK PASS` and `LIVE_DRIFT []`.
- `test-cine-surface-owner{,-sanitize}` registers the completed w38
  surface allocation/lock owner suite
  `tests/astra_wave38/cine_surface_owner_test.c` (owner w38-surface-lease,
  [CINE_SURFACE_OWNER.md](fleet/CINE_SURFACE_OWNER.md)) with the exact
  published closure in the accepted order — authored test +
  `platform/host/cine_surface_owner.c` + `platform/host/cine_frame_copy.c`
  + `runtime/src/address_space.c` — `-Iruntime/include -Iplatform/host`,
  C11 `-O1 -g -Wall -Wextra -Werror`, `-pthread` and the single published
  GNU ld wrap `-Wl,--wrap=d2r_mem_unmap` (the test forwards to the real
  unmap; one injected failure exercises cleanup retry), `timeout 30` per
  executable as published. Sanitizer twins add
  `-fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all` and run with
  `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`
  (repo convention; at least as strict as the owner's published clang
  ASan/UBSan leak-detection run). The portable source-only reproduction
  stays [SURFACE_OWNER_RECIPE.md](fleet/SURFACE_OWNER_RECIPE.md) (w39);
  the lane and the recipe are independent reproductions of the same
  authored suite. Proves the standalone owner only — no Glide integration,
  provider composition, playback or media activation.
- Serving the w40-crt-exit outbox request (Blocking: yes): the generic
  runtime rule now links `DEPS_crt_native := runtime/src/cpu.c` —
  `crt_native`'s bounded stop checks call `d2r_guest_stopped`, and
  `runtime-module-crt_native` failed to link before the fix (undefined
  reference) and passes after, both compilers (module suite:
  `378011 property/ABI cases, 0 lifted comparisons, 34 proposed overrides
  PASS`).

Frozen focused proof (the wave's unique frozen target evidence):
`python3 build/w40-focused-registration/verify.py` freezes the closures
**plus the Makefile/host.mk that register the lanes**, runs
`test-cooperative-exit test-cine-surface-owner test-cine-surface-owner-sanitize
runtime-module-crt_native` inside the snapshot for gcc and clang
sequentially, and reports drift: `gcc make rc 0 PASS groups 6 gate case
lines 48`, `clang make rc 0 … 48`, `DRIFT []`, `VERIFY PASS`
(`build/w40-focused-registration/frozen-egbyh0su/`). Runner discovery is
exactly the three new targets (`check_all.sh --list` diff adds
`test-cine-surface-owner{,-sanitize}`, `test-cooperative-exit` and nothing
else), and both fixtures attribute to their owners
(`test-cine-surface-owner{,-sanitize}` → w38-surface-lease,
`test-cooperative-exit` → w38-exit-propagation). Registration audit after
the edits: `--candidate` on both fixtures → `REGISTERED` with the new
targets, `ci=no` (no CI claim); the default curated census stays at the
current published state `16 candidate(s), 3 gap(s)` (no new gap;
w39-caller-ci already closed the wave-32 callers gap), the census
regression passes unchanged, and the checker was not edited (census
coordination went through the outbox). Existing recipes and skip semantics
are untouched: `test-cine-frame-copy{,-sanitize}` and
`test-cine-frame-session` re-ran green after the edits
(`build/w40-focused-registration/preserved-gcc-*/`), and the fleet gate
`nice -n 10 make -k -j3 poc test runtime` passes at root with the w40
USER32 edits and this wave's DEPS fix (rc=0, all 24 runtime modules PASS,
`fib(10) = 55`; `build/w40-focused-registration/root-aggregate-QULlMblq/`).
That root gate is not a whole-tree green claim: sanitizer suites, host/cine
aggregates and the full `check_all.sh` default suite were not collected
this wave while USER32/CRT review is open — the pending-aggregate debt from
wave 38 grows by this wave's three targets (defaults 71 → 74 targets).

## Wave-42 build-integration registration (build owner: w42-build-integration)

Succeeded terminal w40-focused-registration as sole build-rules owner
([FLEET_WAVE42.md](FLEET_WAVE42.md); wave 41 had no Makefile owner) and
served the exact lane w40-focused-registration deferred in its outbox
handoff (`docs/fleet/outbox/w40-focused-registration.md`, "TO
w40-user32-exit"): `test-user32-cooperative-exit{,-sanitize}` runs
`tests/astra_wave40/user32_cooperative_exit_test.c` (owner w40-user32-exit,
[USER32_COOPERATIVE_EXIT.md](fleet/USER32_COOPERATIVE_EXIT.md)) linked with
exactly the six published runtime sources
`runtime/src/{user32_adapters,user32shim,dispatch,cpu,pe_image,
address_space}.c`, `-Iruntime/include`, `-pthread`, C11
`-O1 -Wall -Wextra -Werror`. No generated contracts and no other
dependency (no FFmpeg, SDL, pkg-config, private fixture or game input);
the fixture bounds its own deadlocks with `alarm()`, so the lane adds no
timeout wrapper. The sanitizer twin carries the repo ASan/UBSan
convention (`-fno-omit-frame-pointer -fsanitize=address,undefined
-fno-sanitize-recover=all` with
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
UBSAN_OPTIONS=halt_on_error=1`).

The lane proves the bounded opt-in USER32 callback stop-propagation
fixture only — `PASS: 11 normal + 11 stopped + 11 legacy cases; nested
ShowWindow/DestroyWindow; lock/depth recovery` — no production USER32
admission, certificate assembly, boot, gameplay or aggregate claim.
`tools/check_all.sh` roster parsing now also reads the wave-41/42
rosters (attribution catch-up through wave 42, e.g.
`runtime/src/dispatch.c` → w42-worker-dispatch), and the new lanes
attribute to the fixture owner (`test-user32-cooperative-exit` →
w40-user32-exit). Per FLEET_WAVE42 only this owner may run a frozen
aggregate, and only against a frozen closure once dependencies complete:
while wave-42 owners are still integrating (several without terminal
reports, and inherited root-review edits uncommitted), no aggregate runs
and lane verdicts bind to each run's own frozen closure. The
fleet-gate discipline also changed this wave: routine
verification is the focused frozen tests below, not a global
`make poc test runtime` pass — root integrates.

`host` builds the SDL host and runs input/GDI bridge checks. `view` builds the
asset viewer. `cine` builds the native cinematic player and runs its data-free
core tests. Headless host runs can use `SDL_VIDEO_DRIVER=offscreen`.

## Sanitizers and additional checks

```sh
nice -n 10 make -j3 runtime-sanitize BUILD_DIR=build/build-steward/manual-san
nice -n 10 make test-sockets-sanitize test-cine-sanitize \
  BUILD_DIR=build/build-steward/manual-adapter-san
nice -n 10 make test-portability
nice -n 10 make portability-audit
```

`runtime-sanitize` instruments all generic runtime modules in a separate
`sanitize/` directory. Existing `test-*-sanitize` targets cover adapter/host
fixtures. Both AddressSanitizer and UndefinedBehaviorSanitizer halt on error;
leak detection is enabled. Cinematic unit tests are actually instrumented and
need no private game assets.

ThreadSanitizer is a separate opt-in target, `test-kernel32-sync-tsan`.
Instruction-export and Unicorn sweeps (`test-integer-flags`,
`test-integer-flags-unicorn`, `test-shift`) need their own fixture/environment
setup. `test-cine-real-sanitize` also needs `CINE_MPQ_DIR` pointing to the user's
archives. The full runner lists these exclusions instead of calling them passed.

`test-winsock` runs inside the `runtime` aggregate (listed in
`RUNTIME_EXTRA_TARGETS`), so the core `make runtime` gate exercises native
sockets through guest imports; `test-winsock-sanitize` is a standalone lane that
the full suite auto-discovers. `test-audio-adapters` /
`test-audio-adapters-sanitize` run the native audio owner’s runner and compare
every PCM sample of its synthetic WAV; the `-sdl` variants additionally compile
and exercise the published SDL3 callback backend (`platform/host/sdl_audio.c`)
under SDL’s dummy audio driver. Runtime modules whose tests link pthreads
(`winshim`, `user32shim`, `mixer`) declare the requirement explicitly via
`LDLIBS_<module>`; do not rely on libcs that fold pthreads into libc.

Focused tests registered on explicit peer request (wave-16 registration route)
also live in `RUNTIME_EXTRA_TARGETS`, so `make runtime` covers them per
compiler: `test-seh-contract` builds `tests/astra_wave16/seh_contract_test.c`
with `runtime/src/seh.c` + `address_space.c` (independent SEH helper-contract
fixture; its `-sanitize` twin is a standalone auto-discovered lane), and
`test-storm-harness` runs `PYTHONDONTWRITEBYTECODE=1 CC="$(CC)" python3
tests/storm_harness_test.py` (asset-free Storm scratch/worker regression that
compiles its own worker with the selected compiler and cleans its unique
`build/w16-storm/worker-*` directories; no sanitizer variant exists because
the harness test owns its compile flags). Neither lane proves end-to-end SEH
integration or real game-archive coverage — see
[SEH_INTEGRATION_REVIEW.md](fleet/SEH_INTEGRATION_REVIEW.md) and
[STORM_HARNESS.md](reversing/STORM_HARNESS.md) for the retained boundaries.

## Entry probe and real-game library

Only boot-lead rebuilds the shared `build/game/libgame114b.a`. The steward reads
it and places probe output in a fresh private directory:

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 120 \
  --out build/build-steward/probe-N
```

Use a new `N` for each run. The exact requested empty-sandbox probe is separate
from boot-lead's installed-data/menu run. Read `report.json`, including reached
stage, import count, first blocker, input identity, and runtime status. Runner
exit zero alone does not prove that guest execution returned successfully.
See [BOOT_RUNNER.md](reversing/BOOT_RUNNER.md) and the steward's
[fleet dashboard](fleet/FLEET_STATUS.md) for measured history.

## Apple CMake project

The project is `platform/apple/CMakeLists.txt`; there is no root CMake project.
Portable Linux checks exercise the core and archive linkage:

```sh
nice -n 10 cmake -S platform/apple -B build/build-steward/apple-core-gcc \
  -DD2R_APPLE_CORE_ONLY=ON -DCMAKE_C_COMPILER=gcc \
  -DCMAKE_C_FLAGS='-Wall -Wextra -Werror'
nice -n 10 cmake --build build/build-steward/apple-core-gcc --parallel 3
ctest --test-dir build/build-steward/apple-core-gcc --output-on-failure
python3 platform/apple/checks/validate.py
```

Repeat with clang and a separate directory. For the installed-SDL callback and
lifecycle checks, configure a fresh directory with
`-DD2R_APPLE_BUILD_SHELL_CHECK=ON -DD2R_SDL3_PROVIDER=find_package`.

macOS/iOS app bundles require Xcode's SDKs, an ARM64-compatible static SDL3
package (or the project's pinned fetch provider), Metal tools, and signing for
a real iPhone. Follow apple-shell's current SDK/signing commands in
[platform/apple.md](platform/apple.md). Linux core/SDL results do not establish
an Apple build, device launch, game integration, or multiplayer readiness.
