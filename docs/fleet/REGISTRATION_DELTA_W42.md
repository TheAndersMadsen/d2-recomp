# Registration delta W42 — completed w40/w41 tests (read-only audit, registration proposal)

Author: w42-registration-delta (test sub-agent). Audit time: 2026-10-07T23:00Z–
23:59Z on the live shared worktree. **Read-only deliverable**: this document
proposes exact registration edits; I edited no Makefile, `host.mk`,
`tools/check_all.sh` or `ci.yml` line. The Makefile/CI owners
(w40-focused-registration, w41-exit-ci) decide and land their own deltas.
Targeted requests are in `docs/fleet/outbox/w42-registration-delta.md`.

Pinned snapshot (SHA-256, `build/w42-registration-delta/evidence/inputs.sha256`):

| File | SHA256 at audit time | State |
|---|---|---|
| `Makefile` | `6b1fa9d3…a38d5` | dirty (inherited wave-40/41 edits preserved) |
| `platform/host/host.mk` | `8e7030eb…43cfc6` | dirty (inherited) |
| `.github/workflows/ci.yml` | `4c423c1f…4ebbf` | dirty (inherited, incl. w41-exit-ci wiring) |
| `tools/check_all.sh` | `839ac2bd…4ed02` | untracked (never committed) |

Later classifications must re-run the tool, not quote this doc.

## 0. Drift addendum (2026-10-07T23:59Z — read before acting on §3)

While this audit was in flight, ownership moved and one group landed:

- **Successor owner.** w40-focused-registration and w41-exit-ci are
  terminal; per `docs/FLEET_WAVE42.md` **w42-build-integration** inherited
  Makefile + `tools/check_all.sh`, and **no wave-42 worker owns
  `ci.yml`** (root owns integration). The §3 Makefile proposals are
  therefore addressed to w42-build-integration and the §7 CI items are
  routed through it/root. The w42-build-integration outbox explicitly asks
  for this delta before its next frozen aggregate.
- **Group A1 landed mid-audit.** w42-build-integration registered
  `test-user32-cooperative-exit{,-sanitize}` (Makefile block "Wave-42
  build-integration registration", lines 1030–1070 at hash `0bff42f7…`,
  `check_all.sh` `representatives` entry at `5da622a6…`) — **verbatim the
  closure this document proposed in §3 A1** (test + the six runtime
  sources, `-Iruntime/include -pthread`, C11 `-O1 -Wall -Wextra -Werror`,
  repo sanitizer twin). Two registered deviations from my text: no
  explicit `timeout` (the fixture's own `alarm()` is the published bound)
  and the header prerequisite is `$(WINSHIM_SEMANTICS_HDRS)` rather than
  my `-MM` header list — equivalent intent. Verified dry-run:
  `evidence/user32_landed_dryrun.txt`; audit now reports
  `REGISTERED … [targets: test-user32-cooperative-exit,
  test-user32-cooperative-exit-sanitize]  ci=no`.
- **Re-audit at addendum time.** Re-running the candidate audit without
  the registered USER32 fixture: **9 of the remaining 10 candidates are
  still UNREGISTERED**; `test_exit_independent.py` stays deliberately
  unregistered (§6). The live registerable set is therefore exactly
  §3 A2–A6, B1–B2, C1 — nothing in §3/§4/§5/§7 else changed (ci.yml and
  `host.mk` hashes unchanged from the pinned snapshot).
- Runner defaults: 74 → 76 with the USER32 pair (§3's "+15" becomes
  "+13" for the remaining groups).

Everything below describes the pinned snapshot plus this addendum; the
A1 rows/entries are historical record.

## 1. Method (what actually ran)

- `python3 tools/check_test_registration.py --candidate <11 files>` → **11
  candidate(s), 11 gap(s)**: every completed w40/w41 test is today
  UNREGISTERED — no make rule, no ci.yml invocation, no curated entry
  (`evidence/candidates.txt`).
- `tools/check_all.sh --list` → 74 default targets (+`runtime-sanitize`
  line = 75 output lines; `evidence/check_all_list.txt`). None of the
  proposed target names below exists.
- `make --no-print-directory -n <name>` for each of the 10 proposed names →
  `No rule to make target` for all (`evidence/absence_dryrun.txt`).
  `make -n test-cooperative-exit test-cine-surface-owner` confirms the
  wave-40 conventions this delta follows (`evidence/existing_wave40_dryrun.txt`).
- `nice -n 10 gcc -MM …` (preprocessor-only dependency generation; no test
  compiled, no test executed; one sequential compiler) pinned the exact
  header closure per C candidate (`evidence/mm_*.d`).
- Tracked/untracked census of every closure source
  (`evidence/closure_tracking.txt`) — see §5 commit ordering.
- `grep "priv/\|assets/"` over all 11 candidates: zero real references (the
  only hit is the `priv/` string literal inside `test_exit_ci.py`'s own
  negative assertion).

No aggregate build, no focused build, no test execution, no boot, no
private-game access, one nice-10 compiler at a time.

## 2. Candidate census — completed vs registration state

| Test file (all paths under `tests/`) | Owner (status doc) | Published verdict | Registration at snapshot |
|---|---|---|---|
| `astra_wave40/user32_cooperative_exit_test.c` | w40-user32-exit | PASS gcc+clang, frozen-d9d363bw | UNREGISTERED |
| `astra_wave40/crt_cooperative_exit_test.c` | w40-crt-exit | PASS gcc+clang, frozen-5bohrnxe | UNREGISTERED |
| `astra_wave40/cine_graphics_lock_test.c` | w40-graphics-publish | PASS gcc/clang/ASan-UBSan, verify-0aeqn934 | UNREGISTERED |
| `astra_wave40/game_runtime_session_test.c` | w40-session-runtime-compose | PASS gcc/clang/ASan-UBSan, run-15y6setn | UNREGISTERED |
| `astra_wave40/test_exit_independent.py` | w40-exit-independent-review | PASS default; `--tsan` **fails by design** (frozen-7o6qe0a8 / -_r26fw5l) | UNREGISTERED — **keep unregistered**, see §6 |
| `astra_wave41/cine_packed_present_test.c` | w41-packed-presentation | PASS gcc/clang/ASan-UBSan + SDL dummy, run-0u5x5cwa | UNREGISTERED |
| `astra_wave41/runtime_session_review_test.c` | w41-session-independent-review | PASS gcc/clang/ASan-UBSan, run-9wdwsxwi | UNREGISTERED |
| `astra_wave41/test_cooperative_certificates.py` | w41-certificate-assembly | OK 5 tests, CC=gcc and CC=clang, LIVE_DRIFT [] | UNREGISTERED |
| `astra_wave41/test_exit_ci.py` | w41-exit-ci | 16/16 PASS | UNREGISTERED |
| `astra_wave41/video_pixel_contract_test.c` | w41-pixel-contract-doc | all checks passed gcc+clang | UNREGISTERED |
| `astra_wave41/worker_stop_binding_test.c` | w41-worker-stop-binding | PASS 7 scenarios ×3 legs, verified-8g0l1il8 | UNREGISTERED |

Excluded from every claim below: runningwave42 tests (Wave42
worker-dispatch owns `runtime/src/dispatch.{c,h}` exclusively; everyone else
read-only there — the lanes in §3 **compile** `dispatch.c` read-only), all
gameplay/boot claims (sole real boot owner: w41-targeted-gameplay), and the
already-accepted frozen early-Linux gameplay closure. Registration is build
wiring, not behaviour, production admission, or macOS/iOS release claims.

## 3. Proposed Makefile targets (owner at snapshot: w40-focused-registration; live owner: w42-build-integration — see §0)

Conventions follow the landed wave-40 block (Makefile lines 981–1028):
repo `CFLAGS` + `-O1 -Werror`, `-Iruntime/include [-Iplatform/host]`,
per-executable `timeout`, `-sanitize` twins carry `-fno-omit-frame-pointer
-fsanitize=address,undefined -fno-sanitize-recover=all` plus
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`,
and a `##` comment block citing each owner's published evidence. Every
recipe writes binaries only under `$(BUILD_DIR)` (unique per run).

### Group A — dependency-free C lanes (synthetic-C eligible)

A1 `test-user32-cooperative-exit{,-sanitize}` — **[LANDED 2026-10-07T23:59Z
by w42-build-integration, verbatim this closure — see §0]**. Serves the
deferred handoff in `outbox/w40-focused-registration.md`
("TO w40-user32-exit"), confirmed by `gcc -MM` (`mm_user32.d`, 8 repo-local
headers):

- sources: `tests/astra_wave40/user32_cooperative_exit_test.c
  runtime/src/user32_adapters.c runtime/src/user32shim.c
  runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c
  runtime/src/address_space.c`
- flags: `-Iruntime/include -pthread`; no wraps (the fixture defines the
  strong `d2r_user32_guest_stopped` itself)
- timeout: owner publishes an internal alarm, no wall bound → propose
  `timeout 60` (registration-side bound, owner to confirm)
- sanitizer twin: **none published** (owner ran gcc+clang normal only) →
  register normal lane now; add the twin only after the owner publishes a
  sanitizer leg (rule: at least as strict as published)

A2 `test-crt-cooperative-exit` — from CRT_COOPERATIVE_EXIT.md §Verification
(`mm_crt.d`, 7 repo-local headers incl. `crt_native.h`):

- sources: `tests/astra_wave40/crt_cooperative_exit_test.c
  runtime/src/crt_native.c runtime/src/cpu.c runtime/src/address_space.c
  runtime/src/dispatch.c runtime/src/pe_image.c`
- flags: `-Iruntime/include -pthread`; no wraps
- timeout: none published → propose `timeout 60` (confirm with owner)
- sanitizer twin: none published → normal only (same rule as A1)
- prerequisite already landed: `DEPS_crt_native := runtime/src/cpu.c` (served
  by w40-focused-registration, outbox RE 2026-10-07)

A3 `test-cine-graphics-lock{,-sanitize}` — exact published closure
(CINE_GRAPHICS_LOCK.md; `mm_gfxlock.d`, 13 repo-local headers incl.
`platform/host/cine.h`, `audio_stub_adapters.h`):

- sources (published order): `tests/astra_wave40/cine_graphics_lock_test.c
  runtime/src/address_space.c platform/host/cine_graphics_lock.c
  platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c
  platform/host/cine_playback_provider.c platform/host/cine_binding.c
  platform/host/cine_decoder_bridge.c platform/host/cine_frame_session.c
  platform/host/cine_frame_copy.c`
- flags: `-DD2R_CINE_BINDING_PLAYBACK -Iruntime/include -Iplatform/host
  -pthread -Wl,--wrap=d2r_mem_unmap -Wl,--wrap=d2r_mem_host_ptr`
- timeout: `timeout 30` (as published)
- sanitizer twin: yes — owner published clang ASan/UBSan
  (`ASAN_OPTIONS=detect_leaks=1:abort_on_error=1`); repo twin env
  (`halt_on_error=1`) is the at-least-as-strict equivalent per the wave-40
  precedent

A4 `test-video-pixel-contract` — VIDEO_PIXEL_CONTRACT.md; single
translation unit (`mm_pixcontract.d`: only `video_driver.h`):

- sources: `tests/astra_wave41/video_pixel_contract_test.c` (nothing else)
- flags: `-Iruntime/include`, `-O0 -g` per owner; no `-pthread`
- timeout: instant; propose `timeout 30`
- sanitizer twin: none published → normal only; byte-order assertions are
  `__BYTE_ORDER__`-guarded (LE branch proven on this aarch64 host)

A5 `test-cine-packed-present{,-sanitize}` — CINE_PACKED_PRESENT.md mock
closure (`mm_packed.d`, 10 repo-local headers):

- sources: `platform/host/cine_packed_present.c
  platform/host/cine_graphics_lock.c platform/host/cine_surface_owner.c
  platform/host/cine_surface_provider_bridge.c runtime/src/address_space.c
  runtime/src/palette.c tests/astra_wave41/cine_packed_present_test.c`
- flags: `-Iruntime/include -Iplatform/host -pthread
  -Wl,--wrap=d2r_mem_host_ptr`; mock mode ignores argv (verified: the
  `argc == 2` assert is inside `#ifdef TEST_SDL`)
- timeout: none published → propose `timeout 60`
- sanitizer twin: yes — owner published clang ASan+UBSan
- **SDL leg stays out of make**: `-DTEST_SDL` needs `-lSDL3` and an argv
  output path — leave it the owner's opt-in, mirroring the
  `test-cine-real-sanitize` external-opt-in convention (add it to the
  runner `external` set thinking only if a lane is ever created)

A6 `test-worker-stop-binding{,-sanitize}` — WORKER_STOP_BINDING.md frozen
recipe (`mm_workerstop.d`, 6 repo-local headers):

- sources: `tests/astra_wave41/worker_stop_binding_test.c
  runtime/src/address_space.c runtime/src/winshim.c runtime/src/cpu.c
  runtime/src/pe_image.c runtime/src/dispatch.c`
- flags: `-Iruntime/include -pthread -lm
  -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap`
- **argv contract**: the fixture requires exactly one scenario argument;
  the recipe must loop the seven published scenarios
  `return host child retry legacy suspended entryrace`, each under
  `timeout 30` (as published), `|| exit 1` on first failure
- sanitizer twin: **only with the owner-published exception**
  `ASAN_OPTIONS=detect_leaks=0` (arena/dispatch globals intentionally remain
  until standalone exit; the repo default `detect_leaks=1` would false-fail)
  + `UBSAN_OPTIONS=halt_on_error=1`
- auxiliary regression legs in the owner's frozen recipe
  (`tests/astra_wave35/thread_membership_test.c`, `winshim_test.c`) are NOT
  part of this lane: `winshim_test` is already a `make runtime` member and
  the membership fixture has its own wave-35 history — registering them here
  would duplicate coverage

### Group B — SDL3 (pkg-config) C lanes (media-eligible)

B1 `test-game-runtime-session{,-sanitize}` — exact portable closure from
GAME_RUNTIME_SESSION.md (`mm_grtsession.d`; 36 repo-local headers + SDL3
via `$(shell pkg-config --cflags sdl3)`; local sdl3 3.4.16, matching the
media preflight's `sdl3 >= 3.2`):

- sources: the published 37-file list — test + `platform/apple/{apple_session,
  apple_audio,apple_lifecycle,apple_user32_input,apple_controls}.c` +
  `platform/host/{sdl_audio,game_session,user32_host_input,sdl_input,
  game_runtime,game_runtime_session,game_audio_binding}.c` + runtime
  `{dsound_adapters,mixer,winshim,dispatch,cpu,pe_image,address_space,
  user32shim,palette}.c` + the 14 kernel32/advapi/user32/gdi32/misc/audio/
  import_gap/boot/socket/winsock adapters (identical member set to the
  existing `GAME_RUNTIME_ADAPTERS_SRC` variable — the Makefile can reuse it)
- flags: `-fno-strict-aliasing -Iruntime/include -Iplatform/host
  -Iplatform/apple $(pkg-config --cflags --libs sdl3) -pthread -lm`
  with wraps `-Wl,--wrap=pthread_create --wrap=pthread_join --wrap=munmap`
- timeout: `timeout 20` (as published); sanitizer twin: yes (published
  ASan/UBSan in the same portable recipe)
- precedent for pkg-config lanes in runner defaults: `test-audio-adapters-sdl`

B2 `test-runtime-session-review{,-sanitize}` — RUNTIME_SESSION_REVIEW.md
fresh-integration recipe: **same source list as B1 with the test swapped**
to `tests/astra_wave41/runtime_session_review_test.c` and **wrappers
reduced to exactly `--wrap=pthread_create --wrap=calloc`** (owner's
"only"), `timeout 15` (as published), sanitizer twin: yes (published).

### Group C — aggregate-only Python lane

C1 `test-cooperative-certificates` — `test-cooperative-exit` pattern:

- recipe: `CC=$(CC) $(PYTHON) tests/astra_wave41/test_cooperative_certificates.py`
  (explicit `CC=` keeps the script's `os.environ.get('CC','cc')` coupling
  visible; check_all also exports `CC` in the environment, so both routes agree)
- the gate freezes tracked Python/C/header closures itself, writes under
  gitignored `build/w41-certificate-assembly/` per-run dirs, ~1.2 s per leg,
  no priv/ dependency (grep-verified)

Runner bookkeeping (all `tools/check_all.sh` edits belong to the same owner):

- `representatives` additions for attribution:
  `test-user32-cooperative-exit → tests/astra_wave40/user32_cooperative_exit_test.c`,
  `test-crt-cooperative-exit → tests/astra_wave40/crt_cooperative_exit_test.c`,
  `test-cine-graphics-lock → tests/astra_wave40/cine_graphics_lock_test.c`,
  `test-video-pixel-contract → tests/astra_wave41/video_pixel_contract_test.c`,
  `test-cine-packed-present → tests/astra_wave41/cine_packed_present_test.c`,
  `test-worker-stop-binding → tests/astra_wave41/worker_stop_binding_test.c`,
  `test-game-runtime-session → tests/astra_wave40/game_runtime_session_test.c`,
  `test-runtime-session-review → tests/astra_wave41/runtime_session_review_test.c`,
  `test-cooperative-certificates → tests/astra_wave41/test_cooperative_certificates.py`
  (rosters attribute the wave-40/41 `tests/astra_wave4{0,1}/` paths to their
  owners).
- `single_pass` set: **no additions** (see §4).
- `public`/`covered` sets: no edits needed — new `test-*:` targets are
  auto-discovered by the existing `^test-[\w-]+:` regex and none belongs in
  `covered` (none runs inside the core aggregates) or `external` (no data
  oracle; the SDL legs use system pkg-config like `test-audio-adapters-sdl`).
- Default-suite growth: +13 remaining targets (A minus the landed A1 pair:
  8, B: 4, C: 1) on top of the +2 the landed A1 already added ⇒ runner
  defaults 74 → 76 now → 89 when the rest land — same pending-debt ledger
  the build owner already tracks for the next aggregate.

## 4. Dual-compiler ledger (no duplicate dualcompiler executions)

| Candidate | Semantics per invocation | Runner (`check_all`) | CI |
|---|---|---|---|
| `test-cooperative-exit` (w38, landed) | self-matrixing: internally gcc AND clang | `single_pass` — once per run (landed) | synthetic Python line, once per runner (landed by w41-exit-ci) |
| `test_exit_independent.py` | self-matrixing + `--tsan` leg that **fails by design** | unregistered | unregistered |
| `test_cooperative_certificates.py` | single-compiler, honours `CC` env | must **not** join `single_pass`: one leg per CC pass = two distinct single-compiler legs, not duplication | synthetic Python line, once per runner, default CC (gcc); macOS leg is clang-equivalent via `/usr/bin/cc` |
| all Group A/B C lanes | one binary per target | normal + `-sanitize` twins, once per CC pass — identical to every existing C lane | normal lanes only; twins stay aggregate-only (standing convention) |

Failure modes to avoid: appending `test-cooperative-certificates` to
`single_pass` would silently drop its clang leg; putting any Group A/B
target into the runtime-matrix job would run it four times
(2 compilers × 2 optimization levels) for no added contract; wiring a
`-sanitize` twin into CI would duplicate what the runner already proves.

## 5. Commit-ordering prerequisites (root, exact)

Lane recipes reference these **currently untracked** files; each group may
land only in/after the commit that adds its sources, or a clean checkout
breaks the lane (same entanglement w40-focused-registration already
recorded for the wave-38 lanes):

| Group | Untracked closure files | Owner READY-TO-COMMIT source |
|---|---|---|
| A2 crt | `runtime/src/crt_native.c`, `runtime/src/crt_native.h` | w40-crt-exit |
| A3 gfxlock | `platform/host/cine_graphics_lock.{c,h}`, `cine_surface_provider_bridge.c`, `cine_playback_provider.c`, `cine_binding.c`, `cine_decoder_bridge.c` | w40-graphics-publish (+earlier cine owners) |
| A5 packed | `platform/host/cine_packed_present.{c,h}` (plus A3's set) | w41-packed-presentation |
| A6 worker-stop | none — all six sources tracked (winshim/cpu/pe_image/dispatch/address_space edits are dirty-but-tracked) | w41-worker-stop-binding (test file untracked) |
| B1/B2 session | `platform/host/{game_runtime,game_runtime_session.{c,h},game_audio_binding,game_session,sdl_audio}.c`, `runtime/src/{mixer,dsound_adapters}.c`, all five `platform/apple/*.c` | w40-session-runtime-compose |
| A1 user32, A4 pixel | only the test files themselves (sources tracked) | w40-user32-exit / w41-pixel-contract-doc |
| C1 certificates | none (gate + `tools/recomp/build_game.py` in owner's list) | w41-certificate-assembly |

Every w40/w41 test file itself (`tests/astra_wave40/`, `tests/astra_wave41/`)
is untracked today and lands with its owner's commit.

## 6. Deliberate exclusions

- `tests/astra_wave40/test_exit_independent.py` stays **unregistered** by its
  owner's explicit decision ("No aggregate gate registration is requested
  for an intentionally failing diagnostic", status w40-exit-independent-
  review). Its default mode is also self-matrixing, so any future
  registration must add it to `single_pass` and never wire `--tsan`
  (it exits 1 on the real, unfixed `dispatch.c` bind_thunk race; the TSan
  diagnostic doubles as the case for the P2 fix, not a lane).
- Nothing from runningwave42 (dispatch integration is Wave42
  worker-dispatch-owned; my lanes only compile `dispatch.c` read-only).
- No gameplay, boot, real-game retranslation, USER32/CRT production
  admission, cooperative-capability activation, or aggregate acceptance is
  implied by any lane here. Lane verdicts bind to each run's own closure;
  `runtime/src/dispatch.c` and `runtime/src/winshim.{c,h}` are under
  concurrent ownership and were observed drifting mid-wave by the w40/w41
  owners themselves.

## 7. Proposed CI delta (owner at snapshot: w41-exit-ci, terminal; no wave-42 ci.yml owner — route through w42-build-integration / root, see §0)

1. `Synthetic C lanes` line += `test-user32-cooperative-exit
   test-crt-cooperative-exit test-cine-graphics-lock test-video-pixel-contract
   test-cine-packed-present test-worker-stop-binding` — all six are
   dependency-free (no FFmpeg/SDL/pkg-config, no priv/), so they belong in
   the both-OS job, not the media job. `-sanitize` twins stay out.
2. `Synthetic Python suites` line += `test-cooperative-certificates` —
   aggregate-only, once per runner (§4). Comment paragraph should cite
   w41-certificate-assembly as evidence source.
3. `media` job lanes += `test-game-runtime-session
   test-runtime-session-review` (pkg-config sdl3; the existing
   `brew install pkg-config ffmpeg sdl3` + preflight step already covers
   their dependency). CI owner runs both lanes on the authoring tree before
   wiring, per this job's standing process.
4. `tests/astra_wave41/test_exit_ci.py`: invoke directly in the synthetic
   Python step (`nice -n 10 python3 tests/astra_wave41/test_exit_ci.py`),
   exactly like the landed `test_cine_metadata_callers.py` precedent — no
   Makefile edit needed, and the registration tool then classifies it
   REGISTERED (ci-direct). Wire it only after items 1–2 land: it asserts
   the synthetic lines still contain the prior lanes (subset checks —
   additive wiring stays compatible, verified by reading its checks) and
   `make -n test-cooperative-exit` still plans the authored gate.
5. After wiring: `python3 tools/check_test_registration.py --candidate
   tests/astra_wave38/test_cooperative_exit.py` must still report
   `REGISTERED … ci=yes` (item 2's append does not touch that invocation),
   and each newly wired candidate flips `ci=no → ci=yes` under
   `--candidate`.

## 8. Assets and dependency summary

- Zero `priv/` and zero `assets/` references across all 11 candidates
  (grep-verified; the only textual hit is a negative assertion string in
  `test_exit_ci.py`). All lanes are authored-fixture synthetic suites.
- External dependency surface: `pkg-config sdl3` for Group B only (already
  a CI media-job contract; 3.4.16 on this host). Everything else: pthread,
  libm, GNU ld wraps.
- Repo-local header closures per lane are pinned in
  `build/w42-registration-delta/evidence/mm_*.d` (generated preprocessor-only).

## 9. Verification commands for this document (all read-only)

```sh
python3 tools/check_test_registration.py --candidate \
  tests/astra_wave40/user32_cooperative_exit_test.c --candidate \
  tests/astra_wave40/crt_cooperative_exit_test.c --candidate \
  tests/astra_wave40/cine_graphics_lock_test.c --candidate \
  tests/astra_wave40/game_runtime_session_test.c --candidate \
  tests/astra_wave40/test_exit_independent.py --candidate \
  tests/astra_wave41/cine_packed_present_test.c --candidate \
  tests/astra_wave41/runtime_session_review_test.c --candidate \
  tests/astra_wave41/test_cooperative_certificates.py --candidate \
  tests/astra_wave41/test_exit_ci.py --candidate \
  tests/astra_wave41/video_pixel_contract_test.c --candidate \
  tests/astra_wave41/worker_stop_binding_test.c
tools/check_all.sh --list
make --no-print-directory -n test-user32-cooperative-exit   # No rule (absence)
sha256sum Makefile platform/host/host.mk .github/workflows/ci.yml tools/check_all.sh
nice -n 10 gcc -MM -std=c11 -Iruntime/include -Iplatform/host \
  runtime/src/user32_adapters.c runtime/src/user32shim.c runtime/src/dispatch.c \
  runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c \
  tests/astra_wave40/user32_cooperative_exit_test.c
```
