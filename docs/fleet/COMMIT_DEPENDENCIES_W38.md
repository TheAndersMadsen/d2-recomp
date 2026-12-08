# Commit dependency inventory — wave 38

Owner: `w38-commit-dependencies` (flash). Read-only inventory for root's
commits; this file owns no implementation. Produced 2026-10-07 22:40–23:00
CEST against HEAD `80c922e556af47c3f89ddbc313fd67c1938c060f` ("docs: wave-10
fleet…"). Everything from wave 11 onward is uncommitted: ~68 tracked-modified
files and a large untracked set. Groups below are minimal dependency-closed
units inside that set, restricted to the briefed areas: terminal w35 thread
membership, terminal w37 runtime adoption, terminal w36 frame build and media
routing.

Method: for each candidate, (1) `nm -u` on working-tree objects to get needed
`d2r_*` symbols, (2) compare against symbol tables of HEAD partners compiled
from `git show HEAD:…`, (3) simulate the **exact post-commit tree** (group
files at working-tree state, everything else at HEAD, including HEAD headers
via an include-path overlay) and run the group's own lanes. One nice-10 GCC at
a time; all outputs under ignored `build/w38-commit-dependencies/`. No git
writes, no production edits, no aggregate, no game boot.

Active mutation observed **during** this inventory (mtimes):

- 22:36:52 — `runtime/src/cpu.c`, `runtime/src/dispatch.c`,
  `runtime/include/d2r/dispatch.h`, `runtime/include/d2r/kernel32_process_adapters.h`,
  `runtime/src/kernel32_process_adapters.c`, `tools/recomp/pcodelift.py`
  (w38-exit-propagation; these files appeared in `git status` between two
  scans minutes apart).
- 22:37:54 — `.github/workflows/ci.yml` (w38-frame-ci).
- Earlier in the evening but owned by active tasks: `Makefile` 22:21:50,
  `tools/check_all.sh` 22:22:05 (w38-runtime-build), `cine_playback_provider.c`
  22:27:44 (w37-cine-provider).

SHA-256 of every group file at inventory time is in
`docs/fleet/status/w38-commit-dependencies.md`; root should re-hash before
committing and treat any mismatch as "group moved, re-verify".

## Group 1 — w35 thread-membership closure (COMMIT-READY, verified today)

Minimal set that compiles, links and passes on the exact post-commit tree
(everything not listed stays at HEAD state):

| Path | git state | Role |
|---|---|---|
| `runtime/src/winshim.c` | tracked, M | w35 owner (`1cfe2591…` = w35 sealed hash, zero drift) |
| `runtime/include/d2r/winshim.h` | tracked, M | w35 owner (`9e45eead…` = w35 sealed hash) |
| `runtime/src/winshim_test.c` | tracked, M | **required inherited** (see proof below) |
| `runtime/src/address_space.c` | tracked, M | **required inherited** |
| `runtime/include/d2r/address_space.h` | tracked, M | **required inherited** |
| `tests/astra_wave35/thread_membership_test.c` | untracked | w35 owner (`2dcb25a8…` = w35 sealed hash) |
| `docs/fleet/THREAD_MEMBERSHIP.md` | untracked | w35 owner |
| `docs/fleet/status/w35-thread-membership.md` | untracked | status |
| `docs/fleet/outbox/w35-thread-membership.md` | untracked | outbox |

Why the inherited files are mandatory, with observed proof:

- Working-tree `winshim.c` references `d2r_mem_can_access`; it is defined in
  working-tree `address_space.c` (line 129) and **absent at HEAD** (0 matches
  in `git show HEAD:runtime/src/address_space.c` and its HEAD header).
  Committing winshim without address_space breaks every link of winshim
  (winshim-layout/semantics, virtualalloc, kernel32-text, dispatch-integration,
  cine-rate, …).
- HEAD `winshim_test.c` FAILS against the new winshim — observed:
  `FAIL head_winshim_test.c:1096: d2r_GetLastError() == D2R_ERROR_FILE_EXISTS`
  (`runtime winshim: FAIL (1 check(s))`). `make runtime` auto-builds this test,
  so the updated `runtime/src/winshim_test.c` must be in the same commit.
- Working-tree `address_space.c` is a pure symbol superset of HEAD (adds
  `d2r_mem_can_access`, `d2r_mem_recovery_{begin,close,ready,recover}`,
  `d2r_mem_try_set_trap`; removes nothing) — safe for all HEAD consumers.

Observed verification (exact post-commit tree: group files at working-tree
state; `dispatch.c`, `cpu.c`, `pe_image.c` and their headers at HEAD via
overlay; GCC, nice-10, outputs in `build/w38-commit-dependencies/g1sim-0xk4tz/`):

```text
thread_membership_test (4 modes): PASS return / PASS exit / PASS cleanup / PASS close
runtime winshim: PASS              (winshim_test, the make-runtime lane)
winshim_layout_test: 196 checks (7 pinned known deviations), 0 failures, 0 traps
winshim semantics: 474 checks, 0 failures
```

Bounded re-verify for root (repository root, one compiler at a time):

```sh
D=build/w38-commit-dependencies/g1sim-0xk4tz
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -Iruntime/include \
  tests/astra_wave35/thread_membership_test.c runtime/src/address_space.c \
  runtime/src/winshim.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap \
  -lm -o $D/v-membership
for m in return exit cleanup close; do timeout 25s $D/v-membership $m; done
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -Iruntime/include \
  runtime/src/winshim_test.c runtime/src/winshim.c runtime/src/address_space.c \
  -lm -o $D/v-winshim && timeout 30s $D/v-winshim
python3 tools/repo_guard.py tree
```

(This reproduces the runs above when the four non-winshim partner files still
match HEAD; if w38-exit-propagation's cpu/dispatch work has landed and is
committed too, the same commands remain the right closure check against that
newer base.) Sealed owner evidence retained at
`build/w35-thread-membership/final-tuhnxd9_/` (GCC+Clang+ASan/UBSan, exit 0).

## Group 2 — w36 cine runtime-routing closure (COMMIT-READY, verified today)

Independent of Group 1 at the symbol level (none of its files references
`d2r_mem_can_access`/recovery/trap additions; links clean against HEAD
address_space):

| Path | git state | Role |
|---|---|---|
| `runtime/src/audio_stub_adapters.c` | tracked, M | w36 routing owner |
| `runtime/include/d2r/audio_stub_adapters.h` | tracked, M | w36 routing owner |
| `tests/claude_wave4/audio_stub_test.c` | tracked, M | **required inherited** legacy lane (cine_routing_test.c `#include`s it) |
| `tests/astra_wave36/cine_routing_test.c` | untracked | w36 routing owner |
| `docs/fleet/CINE_RUNTIME_ROUTING.md` | untracked | w36 routing owner |
| `docs/fleet/status/w36-cine-runtime-routing.md` | untracked | status |
| `docs/fleet/outbox/w36-cine-runtime-routing.md` | **absent** | referenced by the status file as `outbox/w36-cine-runtime-routing.md` but no such file exists under `docs/fleet/outbox/` — discrepancy to resolve (commit is not blocked; the reference is dangling) |

Not in this group (actively owned elsewhere): `cine_playback_provider.*`
(w37-cine-provider, active), `cine_surface_owner.*` (w38-surface-lease,
active). Neither is referenced by the group's link set.

Observed verification (exact post-commit-alone tree: group files at
working-tree state, `dispatch/cpu/pe_image/address_space` sources AND headers
at HEAD; GCC nice-10, `build/w38-commit-dependencies/g3sim-0xk4tz/`):

```text
cine routing: PASS (real IAT/stdcall/EAX, provider, clock/lock failures, tables, counters, teardown)
  (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
```

The two trap lines match the sealed w36 `results.log` exactly. Bounded
re-verify: same two compile commands with
`tests/astra_wave36/cine_routing_test.c` + `runtime/src/audio_stub_adapters.c`
and `tests/claude_wave4/audio_stub_test.c` + `runtime/src/audio_stub_adapters.c`
(plus HEAD-state `dispatch/cpu/pe_image/address_space`), run each binary once.
Sealed evidence retained: `build/w36-cine-runtime-routing/verify-dsc1fcu2/`.

Note: the registered `test-cine-rate` lane also links
`runtime/src/audio_stub_adapters.c`; it additionally needs FFmpeg/SDL and
`platform/host/cine_binding.c` — outside this group's closure and not re-run
here (no FFmpeg claim made either way).

## Group 3 — w37 runtime-thread-adoption (NOT COMMIT-READY yet — changing closure)

| Path | git state | Role |
|---|---|---|
| `platform/host/game_runtime.c` | untracked | w37 adoption owner, stable since 22:26:48 |
| `platform/host/game_runtime.h` | untracked | w37 adoption owner, stable |
| `tests/astra_wave33/game_runtime_prepare_test.c` | untracked | w37 adoption owner (single exact file inside the shared untracked `tests/astra_wave33/`) |
| `docs/fleet/GAME_RUNTIME_PREPARE.md` | untracked | w37 adoption owner |
| `docs/fleet/status/w37-runtime-thread-adoption.md` | untracked | status |
| `docs/fleet/outbox/w37-runtime-thread-adoption.md` | **absent** | status file lists it (as `outbox/w37-runtime-thread-adoption.md`); no w37 outbox files exist under `docs/fleet/outbox/` — dangling reference |

Facts established:

- Hard dependency on Group 1: `game_runtime.c` calls
  `d2r_thread_group_begin/close_admission/join_barrier/end`
  (`D2R_THREAD_GROUP_*` in the header). Group 1 must land first.
- The adoption object further needs the full 14-registrar surface
  (`d2r_register_kernel32_process`, `d2r_register_audio_stubs`, …, observed
  via `nm -u`), so its authored test's verification closure includes
  `runtime/src/kernel32_process_adapters.c`, `cpu.c`, `dispatch.c` — all
  **actively mutating under w38-exit-propagation during this inventory** —
  plus untracked `runtime/src/winsock_adapters.c` (net owner) and the other
  adapter files.
- Sealed runs remain valid historical evidence for their frozen inputs only:
  root `build/w37-runtime-thread-adoption/verify-wuxaz9ip` (DRIFT []) and
  owner `verify-p27adph9` (gcc/clang/sanitize rc 0, `DRIFT []`), both
  retained.
- `make` does not build this test yet; the Makefile comment (wave-36 block)
  deliberately keeps game_runtime out of every link set, and registration
  belongs to active w38-runtime-build (with the four extra wrappers
  `d2r_thread_group_begin`, `d2r_thread_group_end`, `pthread_join`,
  `d2r_mem_unmap`).

Commit-ready condition: after w38-exit-propagation lands (or explicitly
freezes) `cpu.c`, `dispatch.c/h`, `kernel32_process_adapters.c/h`,
`pcodelift.py`, re-freeze and re-run
`python3 build/w37-runtime-thread-adoption/verify.py` (it creates its own
unique run dir and asserts `DRIFT []`), requiring a fresh zero-drift result on
the tree root will actually commit. Not re-run here — running it now would
freeze in-flight w38-exit state, which is exactly what the wave brief forbids
representing as stable.

## Group 4 — w36 frame-build rules (NOT COMMIT-READY — active owner)

| Path | git state | Active owner |
|---|---|---|
| `Makefile` | tracked, M | w38-runtime-build |
| `tools/check_all.sh` | untracked | w38-runtime-build |
| `docs/BUILD.md` | untracked | w38-runtime-build |
| `docs/fleet/FLEET_STATUS.md` | untracked | w38-runtime-build |

The wave-36 frame lanes themselves (`test-cine-frame-copy`,
`test-cine-frame-session`, normal+sanitize twins) are present in the working
Makefile, but all four files are owned by the active w38-runtime-build task
(registering `game_runtime_prepare_test`), and active w38-media-recipe is
verifying the same recipes. Committing now would publish a moving target.
Adjacent active census tool `tools/check_test_registration.py` (w37
registration census) also reads this surface. Revisit after both w38 flash
tasks report READY TO COMMIT; the completed frame-copy/session implementation
files themselves (`platform/host/cine_frame_copy.*`, `cine_frame_session.*`,
their wave-28/29 tests and docs) are terminal and stable, but they only become
a meaningful commit together with, or before, their registered lanes.

## Group 5 — CI media lanes (NOT COMMIT-READY — actively written during inventory)

| Path | git state | Active owner |
|---|---|---|
| `.github/workflows/ci.yml` | tracked, M | w38-frame-ci (mtime 22:37:54, during this inventory) |
| `tests/astra_wave35/test_ci_media_lanes.py` | untracked | w38-frame-ci |
| `docs/fleet/CI_MEDIA_LANES.md` | untracked | w35-ci-media-preflight (terminal author), surface now owned by w38-frame-ci |

The w35 terminal state of these files is superseded by the in-flight w38
frame-ci edits. Do not commit until w38-frame-ci reports READY TO COMMIT and
re-runs both its 16-test CI-lane contract and the updated media tests.

## Recommended order

1. Group 1 (thread membership) — nothing depends on it being later, two groups
   depend on it being earlier.
2. Group 2 (cine routing) — independent; any order relative to Group 1.
3. Group 3 (runtime adoption) — only after Group 1 and after w38-exit lands/freezes.
4. Groups 4/5 — after their active w38 owners finish.

Every group above is a normal, reviewable commit; none requires an opaque
giant commit, and none of the verified commands claims a whole-tree aggregate.
`python3 tools/repo_guard.py tree` was clean during this inventory
(`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`).
No Blizzard binaries, assets or derived code are involved in any listed path.
