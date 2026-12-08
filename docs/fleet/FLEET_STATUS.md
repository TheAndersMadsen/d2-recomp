# Fleet verification dashboard — wave 29/32/34/36/38/40/42 (build owner: w42-build-integration)

Updated: 2026-10-07T23:05Z (w42-build-integration, GLM Flash; the wave-40
snapshot below was written by w40-focused-registration, GLM Flash; the
wave-38 snapshot beneath it was written by w38-runtime-build, GLM Flash; the
wave-36 snapshot beneath it was written by w36-build-frame-lanes, flash; the
wave-34 snapshot beneath it was written by w34-build-media-lanes, flash; the
wave-29 snapshot beneath that was written by terminal w29-build-register, flash, via
the privatebuild status/outbox identity — each successor verification
appended beneath its predecessor). Ownership of this dashboard moved from
w25-build-lanes to w29-build-register per FLEET_WAVE29; per FLEET_WAVE32,
w32-build-finish succeeded the terminal w29-build-register as sole
build-rules owner; per FLEET_WAVE34, w34-build-media-lanes succeeded
w32-build-finish the same way; per FLEET_WAVE36
w36-build-frame-lanes succeeds w34-build-media-lanes the same way; per
FLEET_WAVE38 w38-runtime-build succeeds w36-build-frame-lanes the same way
(wave 39 had no build owner, so w38-runtime-build remained sole owner
through it); per FLEET_WAVE40 w40-focused-registration succeeds
terminal w38-runtime-build the same way; and per FLEET_WAVE42
w42-build-integration succeeds terminal w40-focused-registration the same
way (wave 41 had no Makefile owner). The wave-25, wave-21, wave-18,
wave-15 and wave-11 content is preserved as history below. Snapshot results
describe the hashed sources in each run; later fleet edits require a new
run. Hashes: `<run>/source-sha256.json` (fixtures: `fixture-sha256.json`).

## Wave-42 build-integration registration (build owner: w42-build-integration)

Registered the USER32 lane w40-focused-registration deferred in its outbox
handoff, with the exact w40-user32-exit published closure
([USER32_COOPERATIVE_EXIT.md](USER32_COOPERATIVE_EXIT.md)):
`test-user32-cooperative-exit{,-sanitize}` runs
`tests/astra_wave40/user32_cooperative_exit_test.c` plus exactly
`runtime/src/{user32_adapters,user32shim,dispatch,cpu,pe_image,
address_space}.c`, `-Iruntime/include -pthread`, C11
`-O1 -Wall -Wextra -Werror`; no generated contracts, no FFmpeg/SDL/
pkg-config/private fixture/game input; no extra timeout (the fixture alarms
its own deadlocks). Sanitizer twin carries the repo ASan/UBSan convention.
Both compilers print the owner's published line: `PASS: 11 normal + 11
stopped + 11 legacy cases; nested ShowWindow/DestroyWindow; lock/depth
recovery`. It proves that bounded opt-in fixture only — no production
USER32 admission, certificate assembly, boot, gameplay or aggregate claim.

`tools/check_all.sh` roster parsing now also reads `FLEET_WAVE41.md`/
`FLEET_WAVE42.md` (attribution catch-up through wave 42: e.g.
`runtime/src/dispatch.c` → w42-worker-dispatch,
`runtime/src/winshim.c` → w41-worker-stop-binding), and the new lanes
attribute to the fixture owner (`test-user32-cooperative-exit{,-sanitize}`
→ w40-user32-exit). With the wave-42 roster's `w42-build-integration`
`Owned:` line, `Makefile`/`tools/check_all.sh`/`docs/BUILD.md`/this
dashboard (and repo-guard attribution) resolve to w42-build-integration;
succeeded lanes stay attributed to their original owners (e.g. the
`single_pass` gate → w38-exit-propagation, surface lanes →
w38-surface-lease). Root updated the wave-42 roster mid-flight to carry
this section; no roster file was edited by this owner.

**Verification discipline (changed this wave).** Routine verification is
replaced by focused frozen tests; no routine global `make poc test
runtime` requirement is claimed or run. Per FLEET_WAVE42 only this owner
may run a frozen aggregate, and only when dependencies complete. They do
not, yet: w42-worker-dispatch has published DONE (frozen
`verified-z4xunvej`, live drift `[]` — its dispatch.c/dispatch.h edits are
covered by my frozen USER32 proof `frozen-nrehso2e`), but the remaining
wave-42 owners (census-update, registration-delta, certificate-review,
cine-full-chain, commit-closure, packed-recipe, new-host-headers,
media-teardown-check, memory-gate-review, worker-binding-review) have no
terminal reports, root-review edits from w40/w41 are still uncommitted,
and the inherited `ci.yml` comment trips the wave-25 synthetic-job
contract test (below). **No aggregate was started.** The pending debt
carries forward and grows by this wave's two targets (defaults 74 → 76
targets ⇒ ~155 rows including apple-core ×2 and repo-guard), measured
when the wave-42 mutation settles. The latest frozen aggregate remains
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3` (117 PASS / 0
FAIL / 4 INCOMPLETE); nothing in it was re-run or rehashed. W41 gameplay
(sole boot owner) evidence is untouched; no boot, probe, activation or
gameplay run.

**Inherited failure, recorded not hidden.**
`tests/astra_wave25/test_ci_lane_contract.py` fails 1/16 in this tree:
`test_synthetic_job_is_synthetic_only` finds the literal `'priv/'` inside
the synthetic-job comment text that w41-exit-ci added to `ci.yml` ("no
priv/ access"). Neither `ci.yml` nor the wave-25 test is owned by this
wave; the failure predates and is independent of my edits (HEAD's single
`priv/` sits in the file preamble, outside the job). Proposed fix for
the CI owner/root: reword the comment (e.g. "no private-tree access") or
tighten the test to strip comments before the substring check — do not
delete the coverage.

## Wave-40 focused registration (build owner: w40-focused-registration)

Registered the two stable wave-40 deliverables as focused default-suite
lanes; both closures are dependency-free (no FFmpeg, SDL, pkg-config,
private fixture or game input):

- `test-cooperative-exit`: the completed w38 cooperative-exit Python gate
  `tests/astra_wave38/test_cooperative_exit.py` (owner w38-exit-propagation),
  registered once — it freezes its own core closure and internally builds
  and runs gcc AND clang, so `tools/check_all.sh` gained a `single_pass`
  set and executes it exactly once per run instead of once per CC pass
  (proved live: `--cc gcc --cc clang --target test-cooperative-exit` yields
  exactly one row). Gate evidence this wave: rc 0, `CODEGEN_GATES PASS`,
  48 case lines, both legacy lanes PASS per compiler,
  `EVIDENCE_HASH_CHECK PASS`, `FROZEN_HASH_CHECK PASS`, `LIVE_DRIFT []`.
- `test-cine-surface-owner{,-sanitize}`: the completed w38 surface
  allocation/lock owner suite (owner w38-surface-lease) with the exact
  published closure — `tests/astra_wave38/cine_surface_owner_test.c` +
  `platform/host/cine_surface_owner.c` + `platform/host/cine_frame_copy.c`
  + `runtime/src/address_space.c`, the single `-Wl,--wrap=d2r_mem_unmap`
  wrapper and `timeout 30` per executable; sanitizer twins carry the repo
  ASan/UBSan convention. All four runs (gcc/clang × plain/sanitize) print
  the owner's three published PASS lines. The w39 portable recipe
  ([SURFACE_OWNER_RECIPE.md](SURFACE_OWNER_RECIPE.md)) remains the
  source-only reproduction; lane and recipe are independent.

Also serving the w40-crt-exit outbox request (Blocking: yes): the generic
runtime rule gained `DEPS_crt_native := runtime/src/cpu.c` — without it
`runtime-module-crt_native` failed to link (undefined `d2r_guest_stopped`),
with it the module passes both compilers (`378011 property/ABI cases …
PASS`).

Focused evidence (one `nice -n 10` compiler at a time, unique dirs under
`build/w40-focused-registration/`): live lanes `owner-gcc-g40cfBXq` /
`owner-clang-zwstftwU` (4/4 green), gate run with `LIVE_DRIFT []`, frozen
closure `verify.py` → `frozen-egbyh0su` freezes the inputs **plus the
Makefile/host.mk that register the lanes**: `gcc make rc 0 PASS groups 6
gate case lines 48`, `clang make rc 0 … 48`, `DRIFT []`, `VERIFY PASS`.
Runner: `--list` diff adds exactly the three new targets;
`check-single/20261007T210835Z-vy_omwhk` (single-pass proof, gate →
w38-exit-propagation) and `check-owner/20261007T210850Z-ey26tvag`
(surface lanes → w38-surface-lease, repo-guard PASS).

**Aggregate status (explicit, not green).** The fleet gate `make poc test
runtime` passes at root after the w39 quiesce and the w40 USER32 edits
(rc=0, all 24 runtime modules PASS including `crt_native` and
`user32shim`; `root-aggregate-QULlMblq/`). No global runner aggregate was
started or collected this wave: w40-user32-exit (ready-to-commit) and
w40-crt-exit (pending dependency integration) USER32/CRT work is in root
review, so the whole tree is not claimed green and the wave-38
pending-aggregate debt carries forward, growing by this wave's three
targets (defaults 71 → 74 targets ⇒ ~149 rows including apple-core ×2 and
repo-guard). The latest frozen aggregate remains
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3` (117 PASS / 0
FAIL / 4 INCOMPLETE); nothing in it was re-run or rehashed.

Registration/census: `--candidate` on both fixtures → `REGISTERED` with
the new targets, `ci=no` (no CI claim; `ci.yml` untouched). Default curated
census unchanged at `16 candidate(s), 3 gap(s)`; census regression 8 tests
OK; checker not edited — census coordination went through my outbox (entry
to root for the next census owner). Existing recipes preserved:
`test-cine-frame-copy{,-sanitize}` and `test-cine-frame-session` re-ran
green after the edits (`preserved-gcc-*`). Non-claims: no Glide
integration, provider composition, playback/media activation, USER32/CRT
admission, boot, shutdown, gameplay, Apple-device or whole-aggregate
acceptance follows from any run above; the lanes prove the frozen
cooperative-exit core and the standalone surface owner only.

## Wave-38 runtime lane registration (build owner: w38-runtime-build)

Registered the completed w37-runtime-thread-adoption fixture as focused
default-suite lanes with the exact real published link set —
`platform/host/game_runtime.c` + core six + **all fourteen real registrar
adapters** and the published **24 linker wraps** (14 registrar hooks +
shim/ordinal/dispatch/registry/cwd + `munmap` + the four group/join/unmap
wrappers `d2r_thread_group_begin`, `d2r_thread_group_end`, `pthread_join`,
`d2r_mem_unmap`) — provenance `build/w37-runtime-thread-adoption/
verify.py` (snapshot `verify-p27adph9`,
[GAME_RUNTIME_PREPARE.md](GAME_RUNTIME_PREPARE.md)). This closes the
wave-36 "not registered: game_runtime" entry.

- `test-game-runtime-prepare{,-sanitize}`: `tests/astra_wave33/
  game_runtime_prepare_test.c` with that exact closure, owner-published
  flags (`-O0 -g -Wall -Wextra -Werror -fno-strict-aliasing`), `timeout
  25` per executable. All four runs (gcc/clang × plain/ASan-UBSan): the
  six prepare/retire PASS groups, including the expected injected
  `d2r-user32-adapters: registering USER32.dll!ChangeDisplaySettingsA
  failed` stderr line.
- `test-runtime-retirement-review{,-sanitize}`: serves the w38-runtime-review
  outbox request — same real sources/wraps with
  `tests/astra_wave38/runtime_retirement_review.c` as the single test TU
  (it `#include`s the w33 fixture; the w33 fixture is never a second
  translation unit). All four runs: the native-join-error
  retention/retry/idempotent-retire PASS. Optional review artifact, not
  shutdown acceptance.

Focused evidence (one `nice -n 10` compiler at a time, unique `mktemp`
dirs under `build/w38-runtime-build/`): live lanes
`focused-gcc-PO0rgw`/`focused-clang-US3JX2` — 4/4 green per compiler,
14 PASS groups each; frozen closure `verify-u6gs4imm` freezes the exact
inputs **plus the Makefile/host.mk that register the lanes** and runs the
real make lanes inside the copy: `gcc make rc 0 PASS groups 14`, `clang
make rc 0 PASS groups 14`, `DRIFT []`. Runner discovery/attribution
(`check/20261007T204511Z-h0iobpbu`): all four lanes PASS with
`test-game-runtime-prepare` → w37-runtime-thread-adoption and
`test-runtime-retirement-review` → w38-runtime-review; repo-guard PASS.

**Explicit no-aggregate claim (exact pending aggregate).** No full
aggregate was started, collected or extended this wave: w38-exit-propagation
actively owns `runtime/src/cpu.c`, `runtime/src/dispatch.c`,
`runtime/src/kernel32_process_adapters.c` and `cpu.h`/`dispatch.h`/
`kernel32_process_adapters.h` (w38-runtime-review's final comparison
already recorded concurrent drift in exactly those six files), and other
owners are editing in flight. The latest frozen aggregate remains
`build/privatebuild/aggregate/20261007T193307Z-cvv62sc3` (**117 PASS / 0
FAIL / 4 INCOMPLETE**, 121 rows) — nothing in it was re-run or rehashed,
and **the current whole tree is not claimed green**. Exact pending
aggregate debt for the next build owner: the wave-36 cine-frame lanes (4
targets) plus this wave's four runtime lanes join it (defaults grow 67 →
71 targets ⇒ 145 rows including apple-core ×2 and repo-guard), measured
together with everything that drifted after 19:33Z — at minimum the six
core-exit files above, `runtime/src/winshim.c` and this wave's
registrations — once w38-exit-propagation's mutation settles.

Attribution: `tools/check_all.sh` roster parsing now reads
`FLEET_WAVE37.md`/`FLEET_WAVE38.md` (catch-up through wave 38), so the
core-exit files attribute to w38-exit-propagation and `Makefile`/
`check_all.sh`/`docs/BUILD.md`/this dashboard attribute to
w38-runtime-build. Registration audit after the edits: `--candidate` on
both new fixtures → `REGISTERED [targets: …]`, 0 new gaps; default
curated census stays at the wave-37 published state `16 candidate(s),
4 gap(s)` (the four documented MANUAL_ONLY rows). CI was **not** edited:
wiring the four targets is proposed to the active CI owner
(w38-frame-ci). Existing frame/media lanes re-checked unchanged:
`test-cine-frame-copy{,-sanitize}` → `cine frame copy: PASS (208 checks;
exact pixels, guards, rejected-write preservation)` twice
(`build/w38-runtime-build/preserved-gcc-uermry`). Non-claims: no boot,
run/start API, primary-thread exit boundary, cooperative exit, shutdown,
live-game, gameplay, Apple-device or whole-aggregate acceptance follows
from any focused run above; the fixtures exercise the real prepare/retire
lifecycle and the reviewer's join-error regression only, and the sources
they link are being mutated concurrently by their owners.

## Wave-36 cine-frame lane registration (build owner: w36-build-frame-lanes)

Registered the two completed cine frame regressions as focused
default-suite lanes — exact owner-published frozen link sets
([CINE_FRAME_COPY.md](CINE_FRAME_COPY.md) w28,
[CINE_FRAME_SESSION.md](CINE_FRAME_SESSION.md) w29; identical to the
`tools/run_fleet_fixture.py` specs and [CINE_PORTABLE_RECIPE.md](CINE_PORTABLE_RECIPE.md)
lanes 1/2), **no FFmpeg/SDL/pkg-config dependency, no extra link
flags** — with focused gcc + clang proof, plain + ASan/UBSan per lane,
one `nice -n 10` compiler at a time, unique `mktemp` output directories
under `build/w36-build-frame-lanes/focused-{gcc,clang}-*/`:

- `test-cine-frame-copy{,-sanitize}`: `tests/astra_wave28/
  cine_frame_copy_test.c` + exactly `platform/host/cine_frame_copy.c` +
  `runtime/src/address_space.c`, `-Iruntime/include -Iplatform/host`.
  All four runs: `cine frame copy: PASS (208 checks; exact pixels,
  guards, rejected-write preservation)`.
- `test-cine-frame-session{,-sanitize}`: `tests/astra_wave29/
  cine_frame_session_test.c` + exactly `platform/host/
  cine_frame_session.c` + `platform/host/cine_frame_copy.c` +
  `runtime/src/address_space.c`, `-Iruntime/include -Iplatform/host`.
  All four runs: `cine frame session: PASS (243 checks; authored
  source, sequencing, timing, copy)`.

Sanitizer twins add the owners' published
`-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` and run with `ASAN_OPTIONS=detect_leaks=1:
halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`. The existing media
lanes (`test-cine-rate{,-sanitize}`, `test-audio-async{,-sanitize}`),
their published expected-fail controls and the structural
private-fixture INCOMPLETE rows are untouched; the two fixtures are not
added to `RUNTIME_EXTRA_TARGETS`, `test:` or `runtime`.

**Explicit no-aggregate claim.** No full aggregate was started,
collected or extended this wave: w35-thread-membership actively owns
`runtime/src/winshim.c` (+header) and other owners are editing in
flight, so any aggregate now would measure mid-flight drift. The latest
frozen aggregate remains `build/privatebuild/aggregate/
20261007T193307Z-cvv62sc3` (**117 PASS / 0 FAIL / 4 INCOMPLETE**, 121
rows) — it stays the published snapshot and nothing in it was re-run or
rehashed. The four new lanes join the *next* aggregate (defaults grow
63 → 67 targets ⇒ 137 rows including apple-core ×2 and repo-guard).

Attribution: `tools/check_all.sh` roster parsing now reads
`FLEET_WAVE35.md`/`FLEET_WAVE36.md` (catch-up through wave 36; e.g.
`runtime/src/winshim.c` → w35-thread-membership,
`runtime/src/audio_stub_adapters.c` → w36-cine-runtime-routing), and
the new lanes attribute to their fixture owners
(`test-cine-frame-copy` → w28-cine-copy, `test-cine-frame-session` →
w29-cine-sequence). Registration audit after the edits: `nice -n 10
python3 tools/check_test_registration.py` → `RESULT 12 candidate(s),
0 gap(s)` (unchanged). CI was **not** edited: wiring the four targets
is proposed to the active CI owner (w35-ci-media-preflight) in
`docs/fleet/outbox/w36-build-frame-lanes.md`. Not registered, per
mission: the in-flight `game_runtime` module (w33-runtime-prepare) and
the wave-35 thread-membership/barrier work — both stay absent from
every link set. Non-claims: no decoder, playback, registration,
real-media, boot, gameplay, Apple-device or whole-game acceptance
follows from any focused run above; the fixtures exercise authored
pixels against the completed copy/session helpers only.



## Wave-34 media lane registration (build owner: w34-build-media-lanes)

Registered the two completed wave-31 media lanes as default aggregate
targets — exact owner-published frozen link sets, focused gcc/clang
proof only, **no new frozen aggregate** while other owners are active
(one `nice -n 10` compiler at a time; unique outputs under
`build/w34-build-media-lanes/20261007T200432Z-focused/`). The frozen
aggregate stays `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(**117 PASS / 0 FAIL / 4 INCOMPLETE**, 121 rows; baseline
`20261007T185621Z-v5an03e4`, 105 shared rows unchanged) — nothing above
was re-run or rehashed; the new lanes join the *next* aggregate
(defaults 59 → 63 targets ⇒ 129 rows).

- `test-cine-rate{,-sanitize}` (w31-cine-rate request; CINE_RATE.md
  portable recipe): `cine_rate_test.c` + exactly `cine_binding.c` +
  `audio_stub_adapters.c` + `winshim.c` + `address_space.c`, FFmpeg via
  pkg-config, `-pthread -lm`. The fixture includes `cine_ffmpeg.c` and
  the wave-23 lifecycle fixture — never linked twice. Synthetic
  invocation skips real media (`real clock: SKIP (no private sample
  supplied)`); the real decode stays external `test-cine-real-sanitize`.
  Focused: structural/lifecycle/rate PASS, gcc and clang, plain +
  ASan/UBSan.
- `test-audio-async{,-sanitize}` (w31-audio-async request;
  AUDIO_ASYNC_LIFECYCLE.md closure): 19-source closure (test + 5
  apple + 4 host + 9 runtime), SDL3 via pkg-config, `-fno-strict-aliasing
  -pthread -lm`. Positive run exits 0 (`stop PASS / natural PASS /
  lifecycle PASS`); the `--skip-close` negative control must exit
  exactly 1 printing `atomic_load(&p->active) == 0` — expected-fail
  evidence inside the lane, never a separate failing row; `timeout 15s`
  per executable. Focused: all four runs green.

Registration audit: `nice -n 10 python3 tools/check_test_registration.py`
→ `RESULT 12 candidate(s), 0 gap(s)` (unchanged; both new fixtures were
never curated MANUAL_ONLY rows). CI lane-contract test: 16 tests OK —
no `ci.yml` edit; wiring the four targets into CI is proposed to the CI
owner (w28-ci-next), not applied. repo-guard: clean, 0 violations.

**Live vs frozen:** audio-async closure = 38/38 inputs byte-identical to
the owner's frozen `run-i7t_0nvr` (0 drift). Cine-rate closure matches
frozen `verify-gvo1zijv` except `platform/host/cine_binding.{c,h}` —
FLEET_WAVE34 gave those to w34-cine-playback-adapter and they are being
edited in flight, so the focused rows prove the **live** binding bytes
(`d3dc211b…`/`eee634bc…`), not w31's frozen revision. The roster parser
in `tools/check_all.sh` now also reads `FLEET_WAVE33.md`/`FLEET_WAVE34.md`
(attribution catch-up; e.g. `cine_binding.c` → w34-cine-playback-adapter,
`game_runtime.c` → w33-runtime-prepare), so the next aggregate attributes
through wave 34. The `game_runtime` module is deliberately absent from
every link set; no private fixtures were created; the wave-29 structural
INCOMPLETE rows are preserved as-is. Optional open requests recorded in
docs/BUILD.md (apple-geometry, fixture-extension runner lanes,
cine-frame-session): still open, none blocking.

## Wave-29 acceptance snapshot (fresh frozen aggregate)

Command (run 2026-10-07T19:33Z, exit 1 — **117 PASS / 0 FAIL / 4
INCOMPLETE**, full default aggregate, no probe/game; the exit 1 is exactly
the four INCOMPLETE rows below, all structural private-fixture skips, not
test failures):

```sh
PATH="$PWD/build/apple-shell/tools-venv/bin:$PATH" \
  tools/check_all.sh --out-parent build/privatebuild/aggregate \
  --baseline build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4
```

Run: `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3/`
(summary.tsv, results.json, per-target logs, source/fixture hashes,
drift.json). C11, `-Wall -Wextra -Werror`, `nice -n 10`, `-j3`, gcc and
clang lanes sequential (one compiler at a time), private frozen source
copies, explicit wave-25 baseline. cmake resolved from the pre-installed
`build/apple-shell/tools-venv/bin` via PATH — apple-core passed on both
compilers (gcc 1.67s, clang 1.57s), attributed to w28-identity-repair
(FLEET_WAVE32 records that repair as completed with root reruns on
Linux). repo-guard: clean, 0 violations. Duration ≈ 11.0 minutes
(19:33:07Z → 19:44:09Z). 121 rows: 59 default targets × 2 compilers +
apple-core ×2 + repo-guard (59 = the 51 wave-25 defaults + the 8 new
lanes below).

### New lanes registered this wave (14 rows PASS + 2 rows INCOMPLETE by design)

Served the outstanding root handoffs and the registration audit with
focused proof BEFORE the freeze — one `nice -n 10` compiler at a time,
unique outputs under `build/privatebuild/focused/20261010/07/26T193122Z-5448/`
(gcc and clang lanes sequential; plain + ASan/UBSan per C lane) — then
frozen aggregate proof. Exact owner-published link sets:

- `test-d2s-initial{,-sanitize}` — `tests/astra_wave24/d2s_initial_test.c`
  + exactly `runtime/src/d2s_initial.c` + `runtime/src/d2s.c`,
  `-Iruntime/include`, C11 `-O1` (root-initial-save-acceptance).
  Focused and frozen: `d2s_initial_test: 5897 checks, 0 failures`, both
  compilers, plain + sanitized. Frozen rows PASS ×4 → w24-initial-save.
  335-byte initial-header inspector only; no full-save acceptance.
- `test-save-itemdb` — `tests/astra_wave20/save_itemdb_verify.py --cc
  <compiler>` (the audit's runner-mediated MANUAL_ONLY row, now explicit).
  The driver self-freezes its six inputs into a unique per-run directory
  and asserts the published contract. Focused and frozen:
  `VERIFY: PASS (unit 119 / integration 139 / sanitize 139 / baseline 199,
  0 failures)` on gcc and clang. Frozen rows PASS ×2 →
  w20-save-integration-check.
- `test-d2s-bundle` — `PYTHONDONTWRITEBYTECODE=1 python3
  tests/test_d2s_bundle.py` (the audit's second MANUAL_ONLY row;
  root-registration-audit asked the build owner to resolve both). Live
  tree: `Ran 29 tests … OK` (0 skips). Frozen snapshot: `Ran 29 tests …
  OK (skipped=2)` — the two `RealBundleTests` cases skip because the
  private tree is never copied into a frozen snapshot, so the frozen rows
  are **INCOMPLETE ×2, exit 0** — structural, preserved exactly like
  `test-save-header`, never PASS → w23-bundle-guard.
- `test-dispatch-integration{,-sanitize}` —
  `tests/astra_wave25/dispatch_integration_test.c` + exactly
  `runtime/src/{address_space,cpu,dispatch,pe_image,winshim}.c` +
  `platform/host/game_session.c`, `-Iruntime/include -Iplatform/host`,
  `-pthread -lm`, C11 `-O1` (root-dispatch-integration). Focused and
  frozen: `sessions=3 checked_transfers=27 shim_calls=12`, no sanitizer
  diagnostics, both compilers. Frozen rows PASS ×4 → w25-dispatch-check.
  The negative removal control (`-DNEGATIVE_REMOVE
  -Wl,--wrap=d2r_dispatch_remove_image`) is focused-only evidence that
  the stale cached thunk is rejected before image/arena release
  (`FAIL line 99: traps == (pop < 0 ? 1u : 0u)`, run exit 1) — it must
  fail before release and is never counted as a production failure, so it
  is not an aggregate lane.
- `test-game-input-path{,-sanitize}` — full (not `--core`)
  `tests/astra_wave26/game_input_path_test.c` + exactly
  `platform/host/user32_host_input.c` + `platform/host/sdl_input.c` +
  `runtime/src/user32shim.c` + `runtime/src/address_space.c`,
  `-Iruntime/include -Iplatform/host`, `pkg-config sdl3`, `-pthread`
  (outbox/w28-input-fix: "Build owner may now register full regression,
  not only --core"). Focused and frozen:
  `game_input_path_test: 2091 checks, 0 failures (all contracts)`, both
  compilers, plain + sanitized. Frozen rows PASS ×4 → w28-input-fix
  (its wave-28 claim supersedes w26-input-path on the fixture).
  Synthetic windows only; real-window capture/startup stays open.

Registration state after the edits: `nice -n 10 python3
tools/check_test_registration.py` → `RESULT 12 candidate(s), 0 gap(s)`
(both former MANUAL_ONLY rows now REGISTERED; audit exit 0). The CI
lane-contract test passes unchanged (`PYTHONDONTWRITEBYTECODE=1 python3
tests/astra_wave25/test_ci_lane_contract.py` → 16 tests OK): no CI file
was touched and no new target is referenced by `ci.yml` (wiring new lanes
into CI belongs to the CI owner on request — w28-ci-next is the active
CI owner).

### Deliberately NOT registered this wave

- `tests/astra_wave25/session_completion_test.c` (optional Linux lane,
  root-session-acceptance): stays manual-only. The owner-published recipe
  needs a private parent CMake project registering the frozen
  `platform/apple` subdirectory (no portable in-repo recipe), that
  CMakeLists was under active w28-identity-repair during this round, and
  the combined current-memory acceptance remains blocked on
  w26-memory-review. Revisit after the Apple CMake repair and the
  w26-memory-review combined claim land; the fixture stays runnable by
  hand per SESSION_COMPLETION_RESULTS.md. Decision recorded in
  docs/BUILD.md, not blindly added.

### Dependency freeze vs the wave-25 baseline, snapshot stability, live drift

- vs `20261007T185621Z-v5an03e4` (explicit `--baseline`): sources **1053
  unchanged / 28 changed / 156 added / 0 removed**; fixtures **3/3
  unchanged, 0 drift**. The 28 changed include this wave's registrations
  (`Makefile`, `tools/check_all.sh`, `docs/BUILD.md`,
  `docs/fleet/FLEET_STATUS.md`) and peers' in-flight edits; the 156 added
  are the wave-26..29 test/doc/source files the wave-25 snapshot predates.
- Snapshot stability: the run froze at 19:33:07Z; the frozen copy
  provably contains this wave's registrations (frozen `source/Makefile`
  greps 17 `test-d2s-initial|test-save-itemdb|test-d2s-bundle|
  test-dispatch-integration|test-game-input-path` references; frozen
  `source/tools/check_all.sh` parses rosters through FLEET_WAVE29 and
  carries the five new representatives), and at freeze time the live
  `Makefile` and all five new-lane fixture files byte-matched the frozen
  copies; every verdict binds to `source-sha256.json`.
- **Live drift after the freeze (recorded, not claimed green):**
  `tools/check_all.sh` was extended at ~21:43 local (+2) during the run —
  the only live-vs-frozen difference is the roster lists gaining
  `FLEET_WAVE30/31/32.md` (succession preparation; the Makefile still
  byte-matches the freeze). The wave-30/31/32 rosters landed after the
  freeze and are measured by the NEXT aggregate. The four INCOMPLETE rows
  are structural, not regressions.

Non-claims: no gameplay, boot, canonical game builds, Apple device
execution, determinism, Host/Join, full save compatibility, guest SEH
resume, async IOCP parity, bundle authenticity, real-window input capture,
or audio/cine activation is proven by any of this. No probe was run.
`test-d2s-initial` proves the initial-header inspector only;
`test-dispatch-integration` proves synthetic session teardown only;
`test-game-input-path` proves the scaled-SDL bridge on synthetic windows
only; `test-save-itemdb` proves the driver's frozen 119/139/139/199
contract only; `test-d2s-bundle`'s aggregate rows are structural skips.

### Succession record (FLEET_WAVE32)

FLEET_WAVE32: "w32-build-finish (GLM Flash) succeeds terminal
w29-build-register as sole build-rules owner. Collect existing aggregate
PID 557647 under build/privatebuild/aggregate/20261007T193307Z-cvv62sc3;
do not duplicate it." That process finished normally at 19:44:09Z while
this terminal report was being prepared — the run above is complete, no
duplicate was started, and every published number was re-derived from its
artifacts. The terminal w29 status/outbox
(`docs/fleet/{status,outbox}/privatebuild.md`) carry the exact verify
commands, the focused-evidence paths, the live-drift note above, and the
open work list (session-lane revisit conditions; CI wiring for the new
lanes on request).

### Successor verification (w32-build-finish, 19:51–19:56Z)

The successor collected PID 557647 to completion (no second aggregate, no
detached watcher; completion evidence is the wrapper's own
`AGGREGATE EXIT 1` plus the driver `RESULT` line) and independently
re-derived every figure from the artifacts. All confirmed: summary.tsv
recounts to exactly **117 PASS / 0 FAIL / 4 INCOMPLETE** over 121 rows; the
4 INCOMPLETE rows are `test-save-header` ×2 (`OK (skipped=3)`) and
`test-d2s-bundle` ×2 (`OK (skipped=2)`), row exit 0 each — structural
private-fixture skips, preserved; join on target name against the wave-25
baseline shows **0 status changes on all 105 shared rows** (delta = the 16
new-lane rows only); drift 1053/28/156/0 + fixtures 3/0/0/0. Live focused
re-checks this session (gcc, unique `build/w32-build-finish/…` dirs)
reproduced every published number: `d2s_initial_test: 5897 checks,
0 failures` (exact published link set); `sessions=3 checked_transfers=27
shim_calls=12`; `game_input_path_test: 2091 checks, 0 failures (all
contracts)`; `VERIFY: PASS (unit 119 / integration 139 / sanitize 139 /
baseline 199, 0 failures)`; `Ran 29 tests … OK` live. The 21:43-local
`check_all.sh` live edit was this successor's roster extension to
`FLEET_WAVE30/31/32.md`, verified with the focused run
`build/w32-build-finish/check/20261007T194406Z-e1g8gl8s/` (`cine` →
w31-cine-rate, PASS 0.53s; repo-guard PASS 0.06s). Immutable hashes:
run manifest = 1237 source files + 3 fixtures; frozen
`Makefile` `e58a3d90183d105175b13d6ea323f6ea17bf4acd886fe8ebaa124b26d7d8e694`
byte-matches the live tree (all lane verdicts bind to it); frozen
`tools/check_all.sh` `c41292e2556732209b0b0f5d69955bbc90db51b653ef09fa92b9faff4b578551`
and `docs/BUILD.md` `740f4e85e704dc3bd64e17a8486d8ccd307428d3b767de7413436288f150db7b`
are the exact measured revisions. Open follow-up routed to
w31-fixture-extension in `docs/fleet/outbox/w32-build-finish.md`: the
portable runner's `initial-save` spec still lists `runtime/src/d2s_test.c`,
which duplicates `main` at link time (reproduced: `multiple definition of
main` at `d2s_test.c:1330` vs `d2s_initial_test.c:55`; the correct link
set passes 5897/0).

## Wave-25 history (build owner: w25-build-lanes, preserved)

Command (run 2026-10-07T18:56Z, exit 1 — **103 PASS / 2 INCOMPLETE**, full
default aggregate, no probe/game; the exit 1 is exactly the two INCOMPLETE
rows below, both structural fixture skips, not test failures):

```sh
PATH="$PWD/build/apple-shell/tools-venv/bin:$PATH" \
  tools/check_all.sh --out-parent build/w25-build-lanes/aggregate \
  --baseline build/w21-aggregate/aggregate/20261007T182637Z-jw8ri_8q
```

Run: `build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/`
(summary.tsv, results.json, per-target logs, source/fixture hashes,
drift.json). C11, `-Wall -Wextra -Werror`, `nice -n 10`, `-j3`, gcc and clang
lanes sequential (one compiler at a time), private frozen source copies,
explicit wave-21 baseline. cmake resolved from the pre-installed
`build/apple-shell/tools-venv/bin` via PATH — apple-core passed on both
compilers (gcc 1.52s, clang 1.42s), now attributed to w24-apple-identity-wire.
repo-guard: clean, 0 violations. Duration ≈ 10.6 minutes (18:56:21Z →
19:06:57Z). 105 rows: 51 default targets × 2 compilers + apple-core ×2 +
repo-guard.

**This is not an "all checks pass" claim**: 103 of 105 lanes PASS; the 2
INCOMPLETE lanes are `test-save-header` ×2, which skip 3 of 16 cases because
the authored `FleetHero.d2s` fixture is game bytes and is never copied into a
frozen snapshot (repo policy). 13/16 cases ran; the skips are visible in the
logs, and the lane exits 0 with `OK (skipped=3)`. The structural skip is
preserved as INCOMPLETE exactly as in the wave-21 baseline.

### New lanes registered this wave (all 10 rows PASS)

Served the outstanding peer registration requests with focused proof BEFORE
the freeze, then frozen aggregate proof (exact owner link sets; standalone
lanes so discovery attributes each suite):

- `test-async-source{,-sanitize}` for
  `tests/astra_wave22/async_source_test.c` (w22-async-source request,
  repo-root `outbox/w22-async-source.md`): links exactly winshim.c +
  address_space.c, `-pthread`, C11 `-O1 -Werror`. Focused
  `build/w25-build-lanes/focused/{gcc,clang}/`: 522 checks, 0 failures,
  normal + ASan/UBSan, both compilers — measured against the CURRENT live
  winshim.c (Bink-era edits included). Frozen rows: PASS ×4. The optional
  `-DD2R_ASYNC_SOURCE_FAULT_TESTS` allocation variant (531 checks) is not
  part of the lane. Proves the submission-time write-source readability
  preflight only; OVERLAPPED permission/lifetime, pending revalidation and
  port generations remain open (adapters/IOCP.md).
- `test-seh-recovery{,-sanitize}` for
  `tests/astra_wave22/seh_recovery_test.c` (w22-seh-recovery request,
  repo-root `outbox/w22-seh-recovery.md`): links exactly cpu.c +
  address_space.c + seh_activation.c + `-Iruntime/include`. Focused: `seh
  recovery callbacks: PASS` + `seh recovery boundaries: PASS (…; no guest
  restoration)`, normal + sanitizers, both compilers. Frozen rows: PASS ×4.
  Proves the opt-in explicit host recovery-boundary protocol only; no guest
  resume, no wrapper integration, activation stays default-off
  (reversing/SEH_RECOVERY.md).
- `test-apple-identity` for `tests/test_apple_game_identity.py`
  (w23-apple-identity request, its exact proposed recipe
  `PYTHONDONTWRITEBYTECODE=1 $(PYTHON) …`): focused `Ran 30 tests … OK` on
  both compilers. Frozen rows: PASS ×2 (attribution w23-apple-identity).
  Synthetic-only, per-run tempdirs, no `priv/` access. Identity validation is
  not authenticity; the Apple launch gate stays closed.

### Deliberately NOT registered this wave

- `tests/test_d2s_bundle.py` (w23-bundle-guard): its owner published no
  registration request and classified it "standalone, needs no make target"
  (also the current registration audit's annotation); its real-bundle cases
  would only skip inside frozen snapshots (private tree not copied). Direct
  command re-verified this session: `nice -n 10 python3 tests/test_d2s_bundle.py`
  → `Ran 29 tests … OK`.
- `tests/astra_wave20/save_itemdb_verify.py` (MANUAL_ONLY in the audit):
  runner-mediated integration driver whose integration lane registration is
  future build-owner work, outside the wave-25 brief; surfaced to
  w24-test-catalogue in this owner's outbox.

Registration audit after the edits: `nice -n 10 python3
tools/check_test_registration.py` → `RESULT 12 candidate(s), 2 gap(s)` —
exactly the two documented MANUAL_ONLY rows above; `--candidate
tests/test_apple_game_identity.py` → REGISTERED `[targets:
test-apple-identity]`, 0 gaps. A nonzero audit exit with exactly those rows
is the expected state.

`check_all.sh` now parses the wave-19/20/21/22/23/24/25 rosters (in addition
to 11/15/16/17/18) — including the wave-24 successor `### owner (model)`
entries — newest wave wins per path. Attribution in this snapshot reflects
the active fleet: e.g. `address_space.c` → w24-memory-recovery,
`seh_activation.h` → w23-public-cpp while `seh_activation.c` stays
w22-seh-recovery, `platform/apple/CMakeLists.txt` → w24-apple-identity-wire,
`Makefile`/`check_all.sh` → w25-build-lanes (wave-25 preamble), and the new
lanes attribute to their fixture owners as listed above.

### Dependency freeze vs the wave-21 baseline, snapshot stability, live drift

- vs `20261007T182637Z-jw8ri_8q` (explicit `--baseline`): sources **956
  unchanged / 34 changed / 91 added / 0 removed**; fixtures **3/3 unchanged,
  0 drift**. The 34 changed include this wave's registrations (Makefile,
  tools/check_all.sh, docs/BUILD.md) and peers' in-flight edits
  (`runtime/src/winshim.c` + `.h`, `runtime/src/address_space.c` + `.h`,
  `runtime/src/audio_stub_adapters.c` + `.h`, `runtime/include/d2r/
  seh_activation.h`, `runtime/include/d2r/video_driver.h`,
  `platform/apple/apple_session.h`, `platform/apple/CMakeLists.txt`,
  `tools/recomp/build_game.py` + test, fleet bookkeeping).
- Snapshot stability: the run froze at 18:56:21Z; the frozen copy provably
  contains this wave's registrations (frozen `source/Makefile` greps 11
  `test-async-source|test-seh-recovery|test-apple-identity` references, frozen
  `source/tools/check_all.sh` 3 — its three new `representatives[…]` lines)
  and is byte-identical to the live owned files at freeze time; every verdict
  binds to `source-sha256.json`.
- **Live drift after the freeze (recorded, not claimed green):** peers keep
  editing (the registration audit tooling itself changed during this task);
  anything moved after 18:56:21Z is measured by the NEXT aggregate. The two
  INCOMPLETE rows are structural, not regressions.

Non-claims: no gameplay, boot, canonical game builds, Apple device execution,
determinism, Host/Join, full save compatibility, guest SEH resume, async IOCP
parity, or bundle authenticity is proven by any of this. No probe was run.
`test-seh-recovery` proves explicit host-recovery bookkeeping only;
`test-async-source` proves the submission gate only; `test-apple-identity`
proves a synthetic CLI contract only.

### Successor verification (privatebuild, T3-owned successor, 19:12Z)

The terminal w25-build-lanes report landed while the aggregate was still
running (root observed the launching shell, PID 436976, alive after 3m39s).
The successor recovered the live process — alive and progressing at +4m23s
(gcc `test-owned-adapters` lane) and +7m35s (clang lane 5) — let it finish
without starting a duplicate aggregate, and re-derived every published number
from the completed run. All verified: summary.tsv/results.json recount to
exactly **103 PASS / 0 FAIL / 2 INCOMPLETE** (105 rows; runner `RESULT` line
and exit 1 = the two structural skips); duration 18:56:21Z → 19:06:57Z;
apple-core 1.52s/1.42s; drift 956/34/91/0 + fixtures 3/0/0/0; live `Makefile`
(`f2a000d5…`) and `tools/check_all.sh` (`ef75f7fd…`) still byte-match the
frozen copies, as do all five new-lane fixture files; focused binaries for
both compilers exist under `build/w25-build-lanes/focused/` with the clang
evidence log (`clang-run.log`); the gcc focused console log was not preserved,
so the frozen gcc rows are the gcc evidence. Live re-checks this session:
`nice -n 10 python3 tools/check_test_registration.py` → `RESULT 12
candidate(s), 2 gap(s)`; `nice -n 10 python3 tests/test_d2s_bundle.py` →
`Ran 29 tests … OK`. One correction was made to the paragraph above (the
frozen check_all.sh lane-reference count: 3, not 5). Still open from root's
build-owner handoffs — recorded, not started: register
`tests/astra_wave24/d2s_initial_test.c` (+d2s_initial.c+d2s.c, sanitizer
twin), `tests/astra_wave25/dispatch_integration_test.c`
(+address_space/cpu/dispatch/pe_image/winshim.c+game_session.c,
`-Iruntime/include -Iplatform/host -pthread -lm`, negative removal control),
and optionally the `session_completion_test.c` Linux lane; details in
`docs/fleet/status/privatebuild.md` and `docs/fleet/outbox/privatebuild.md`.

## Wave-21 history (build owner: w21-aggregate, preserved)

w21-aggregate published the 18:26Z frozen aggregate at **93 PASS / 2
INCOMPLETE** (`build/w21-aggregate/aggregate/20261007T182637Z-jw8ri_8q/`,
cmake-equipped, apple-core ×2 PASS, repo-guard clean, ≈10.5 min). Both
wave-18 blockers were resolved in that snapshot (test-recomp ×2 via root's
`_flag_facts` fix at `tools/recomp/pcodelift.py:2462`; test-xcheck ×2 via
owner-expanded DC6 flip expectations), and it registered
`test-async-preflight{,-sanitize}` (w19-async-preflight) and
`test-seh-activation{,-sanitize}` (w20-seh-activation) — all 8 frozen rows
PASS. The 2 INCOMPLETE rows were `test-save-header` ×2 (structural
game-bytes-fixture skips, `OK (skipped=3)`) — the same rows this dashboard
preserves. Its live-drift note (winshim/audio-stub/seh_activation/build_game
edits after 18:26:37Z) is exactly what this wave's aggregate went on to
measure. Registration audit at its freeze: 6 candidates, 0 gaps. Full text:
`docs/fleet/status/w21-aggregate.md` and its outbox.

## Wave-18 history (build owner: w18-build, preserved)

w18-build collected the 17:53Z frozen aggregate at **73 PASS / 4 FAIL**
(`build/w18-build/aggregate/20261007T175327Z-vfty7h0o/`, cmake-equipped):
test-recomp ×2 was the then-live pcodelift `_flag_facts` TypeError (fixed by
root afterwards, measured green in wave 21), test-xcheck ×2 was the DC6 flip
expectation mismatch (fixed live by its owner, measured green in wave 21). It
registered `test-file-access{,-sanitize}` (w18-file-fixture) and the four
manual-only suites `test-save-header`, `test-drlg-harness`, `test-doc-links`,
`test-mapview` (w16-test-registration) with focused live proof, and served
w19-apple-completion's combined-verification request at the frozen hashes
(apple-core 5/5 both compilers on the tree containing the winshim drift w19
flagged). The join-wrap instrumentation proposal stayed forwarded to root
unimplemented (`platform/apple/CMakeLists.txt` was not build-owner owned).
Full text: `docs/fleet/status/w18-build.md` and its outbox.

## Wave-15 history (build owner: w15-build, preserved)

w15-build ran the 17:11Z snapshot (69 PASS / 4 FAIL: pcodelift `liftd`
NameError ×2 — since fixed by root — and apple-core `cmake: command not
found` ×2 — since closed by the venv cmake PATH), fixed `LDLIBS_mixer :=
-pthread`, added the `test-winsock` aggregate lane and
`test-memory-access{,-sanitize}`, registered `tests.test_third_party`, and
proved the post-snapshot registrations with a 17:26Z frozen supplemental run
(5/5 PASS). Full text in `docs/fleet/status/w15-build.md` history and its
outbox.

## Wave-11 history (steward content, preserved)

Final wave-11 snapshot (both compilers, after owner fixes) — run
2026-10-07T16:42Z, exit 0, 23/23 PASS —
`build/build-steward-wave11/20261007T164205Z-k6dmm5mg/`: poc, test, runtime
(22 modules), host, runtime-sanitize, kernel32 sync/files sanitize, 4 audio
adapter lanes (12916/12946 checks, WAV 4800 frames exact), repo-guard, gcc
16.1.1 + clang 22.1.8, no skips. Wave-11 blockers fixed in it: stale
sync/files registration-table expectations (27→29 rows), gcc -O1 mixer
maybe-uninitialized, winshim IOCP large-write allocation hang. Not covered by
that snapshot: cine, Apple portable CMake, winsock/xcheck/net/portability
targets, boot probe. Full per-target tables, runner tooling notes and probe
history of wave 11 live in `docs/fleet/BUILD_EVIDENCE_W12.md`,
`build/build-evidence-wave12/` and the wave-10/11 runs under
`build/build-steward*/`.
