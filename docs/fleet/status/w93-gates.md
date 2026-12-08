# w93-gates — GCC 16.1.1 / Clang 23.1.5 baseline + P1–P5 regression fixes

Status: DONE (2026-12-07). Base HEAD `5dd2c8e9` (branch `t3/configure-recurring-scheduler-tick`).

## Toolchain & Clang 23.1.5 Upgrade Finding
- Compilers tested: `gcc (GCC) 16.1.1 20260430`, `clang version 23.1.5` (`aarch64-unknown-linux-gnu`; upgraded from Clang 22.1.8 since `w90-gates` on 2026-10-28).
- **Clang 23.1.5 regression caught and resolved by root:**
  - On unmodified `HEAD 5dd2c8e9`, Clang 23.1.5's `-Wunused-but-set-global` (enabled under `-Wall -Wextra -Werror`) rejected `runtime/src/user32shim.c`:
    - `runtime/src/user32shim.c:216:17: error: variable 'g_clipboard_hwnd' set but not used [-Werror,-Wunused-but-set-global]`
    - `runtime/src/user32shim.c:223:17: error: variable 'g_clip_active' set but not used [-Werror,-Wunused-but-set-global]`
  - That broke `test-gdi32`, `runtime-module-user32shim` (plain + sanitize), and every Clang target linking `runtime/src/user32shim.c`.
  - Root removed the unused write-only globals (`g_clipboard_hwnd`, `g_clip_active`, `g_clip_x0..y1`) in `runtime/src/user32shim.c`.
  - **Full Clang 23.1.5 sweep after root's fix:** zero `-Werror` warnings across every `runtime/src/*.c`, `runtime/src/*_test.c`, `platform/host/*.c`, `platform/apple/*.c`, `platform/apple/checks/*.c` (excluding pre-existing orphaned R5 `excel_*.c` and `app_bootwiring_test.c` API mismatches, none of which are compiler drift), `make runtime runtime-sanitize` (72/72 PASS), all 19 `check_all` patched/related targets (36/36 PASS), and 11 extra Clang C targets (`host`, `cine`, `test-gdi32-sanitize`, `test-game-input-path`, `test-audio-async`, `test-audio-adapters`, `test-dispatch-integration`, `test-user32-cooperative-exit`, `test-cine-frame-copy`, `test-cine-frame-session`, `test-cine-surface-owner`: 12/12 PASS including `repo-guard`).

## Landed Patches (P1–P5 + Pin Cascade)
- **P1 (R1 — `D2.LNG` PE32 fixtures, post-gap A6 `3c20cb59`):**
  - `tests/astra_wave62/resource_transfer_test.c`: skip `D2.LNG` in the MPQ archive write loop and write the authored synthetic `pe` to `D2.LNG` (mirroring `platform/apple/checks/resources_test.c`).
  - `tests/astra_wave71/apple_library_build_test.py`: write `pe` for both `'Game.exe'` and `'D2.LNG'`.
  - `tests/astra_wave66/recipe.py`: same `pe if name in ('Game.exe', 'D2.LNG') else archive` fix alongside its `primary_host_recipe.py` pin bump.
- **P2 (R2 — `d2r_rsrc_set_module` link dependency after `79502929`):**
  - Added `runtime/src/kernel32_rsrc_adapters.c` right after `runtime/src/misc_adapters.c` in:
    - `tests/astra_wave41/test_runtime_session_recipe.py`
    - `tests/astra_wave55/recipe.py`
    - `tests/astra_wave62/primary_host_recipe.py`
    - `tests/astra_wave48/game_media_session_recipe.py`
    - `misc_adapter` lane of `tests/glm_wave1/integration_acceptance.py`
- **P3 (R3 — `_ex` shim registrar fault-injection wraps after `a871b4d2`):**
  - `Makefile`: purely additive insertion of `-Wl,--wrap=d2r_register_shim_ex` and `-Wl,--wrap=d2r_register_shim_ordinal_ex` into `GAME_RUNTIME_WRAPS` (+2/-0 lines).
  - `tests/astra_wave33/game_runtime_prepare_test.c`: added `__real_d2r_register_shim_ex`, `__wrap_d2r_register_shim_ex`, `__real_d2r_register_shim_ordinal_ex`, and `__wrap_d2r_register_shim_ordinal_ex` calling `registration_failure()`.
  - `tests/astra_wave50/cine_install_recipe.py` & `tests/astra_wave50/cine_install_test.c`: added `-Wl,--wrap=d2r_register_shim_ex` and matching `__wrap_d2r_register_shim_ex`.
  - `tests/astra_wave48/game_media_session_recipe.py` & `tests/astra_wave48/game_media_session_test.c`: added `--wrap=d2r_register_shim_ordinal_ex` and matching `__wrap_d2r_register_shim_ordinal_ex`.
- **P4 (R4 — `_ex` capture stubs in Bink lifecycle fixture after `a871b4d2`):**
  - `tests/astra_wave23/bink_lifecycle_test.c`: added `d2r_register_shim_ex` and `d2r_register_shim_ordinal_ex` stubs forwarding to `d2r_register_shim` and `d2r_register_shim_ordinal`.
- **P5 (R9 — `check_all.sh` snapshot missing `.github`):**
  - `tools/check_all.sh`: added `'.github'` to the snapshot copy tuple so `test-build-registration` sees `.github/workflows/ci.yml` inside isolated snapshots.
- **P1/P2 Pin Cascade:**
  - Updated SHA-256 pins:
    - `tests/astra_wave62/primary_host_recipe.py`: `4db5d989acf491acb1a682bffca2672d5866f42e1e8418feb36ba4909247c143`
    - `tests/astra_wave62/resource_transfer_test.c`: `ddcefc7f1af9853b2ce996a4a843aea07462d91c3cc571639eccc4f9890f49ea`
    - `tests/astra_wave71/apple_library_build_test.py`: `30a56b633b0d7aa379f3e27a768dee7614877473f0bd8460f6f5790370b24b25`
  - Updated in `tests/astra_wave71/apple_library_build_test.py` (`ACCEPTED`), `tests/astra_wave66/recipe.py` (`ACCEPTED`), `tests/glm_wave66/registration_test.py` (`ACCEPTED`), and `tests/glm_wave75/registration_test.py` (`ACCEPTED`).
  - In `tests/glm_wave66/registration_test.py` and `tests/glm_wave75/registration_test.py`, patched entries set `commit = None` (skipping the historical `git show <old-commit>:<rel>` check while still strictly asserting `live == sha`; unchanged entries still assert both `live == sha` and `git show <commit>:<rel> == sha`).

## FILES
Tracked files modified/created by `w93-gates` (18 files, strictly within assigned ownership; `runtime/src/user32shim.c` was edited by root):
- `Makefile` (+2/-0)
- `tools/check_all.sh` (+1/-1)
- `tests/astra_wave23/bink_lifecycle_test.c` (+12/-0)
- `tests/astra_wave33/game_runtime_prepare_test.c` (+19/-0)
- `tests/astra_wave41/test_runtime_session_recipe.py` (+1/-0)
- `tests/astra_wave48/game_media_session_recipe.py` (+2/-0)
- `tests/astra_wave48/game_media_session_test.c` (+12/-0)
- `tests/astra_wave50/cine_install_recipe.py` (+2/-1)
- `tests/astra_wave50/cine_install_test.c` (+15/-0)
- `tests/astra_wave55/recipe.py` (+1/-1)
- `tests/astra_wave62/primary_host_recipe.py` (+1/-1)
- `tests/astra_wave62/resource_transfer_test.c` (+3/-1)
- `tests/astra_wave66/recipe.py` (+2/-2)
- `tests/astra_wave71/apple_library_build_test.py` (+2/-2)
- `tests/glm_wave1/integration_acceptance.py` (+2/-1)
- `tests/glm_wave66/registration_test.py` (+15/-11)
- `tests/glm_wave75/registration_test.py` (+13/-9)
- `docs/fleet/status/w93-gates.md` (new)

Untracked build/log outputs (strictly confined to `build/w93-114d/gates/`, 566M total; `/srv/dev` at 56%):
- `build/w93-114d/gates/baseline/`
- `build/w93-114d/gates/check_all/20261207T052324Z-m3y0lw30/`
- `build/w93-114d/gates/check_all_clang23/20261207T053100Z-8mlu9ygo/`
- `build/w93-114d/gates/reg-snap/`
- `build/w93-114d/gates/logs/`

## VERIFY

### 1. Canonical Baseline (post-`user32shim.c` fix, isolated snapshot under `build/w93-114d/gates/baseline/src`)
Commands:
```sh
nice -n 10 make -C build/w93-114d/gates/baseline/src -j3 BUILD_DIR=build/gcc poc test runtime runtime-sanitize
nice -n 10 make -C build/w93-114d/gates/baseline/src -j3 CC=clang BUILD_DIR=build/clang runtime runtime-sanitize
```
Observed output:
```text
GCC_RC=0
CLANG_RC=0
=== GCC ===
72
GCC warnings/errors: 0
=== CLANG ===
72
CLANG warnings/errors: 0
```
(72 = 36/36 `PASS runtime/*` + 36/36 `PASS runtime/*` under `runtime-sanitize`, plus all 21 `RUNTIME_EXTRA_TARGETS`, `poc`, and `test`, with zero warnings or errors on both GCC 16.1.1 and Clang 23.1.5.)

### 2. All 15 Patched Targets + `test-apple-primary-library-build` + `test-runtime-retirement-review(+san)` + `test-integration-driver` (GCC 16.1.1 & Clang 23.1.5)
Command:
```sh
bash tools/check_all.sh --out-parent build/w93-114d/gates/check_all --jobs 3 \
  --target test-apple-resource-transfer \
  --target test-audio-cleanup-retry \
  --target test-audio-cleanup-retry-sanitize \
  --target test-audio-runtime-integration \
  --target test-audio-runtime-integration-sanitize \
  --target test-owned-adapters \
  --target test-primary-adapter \
  --target test-primary-host \
  --target test-game-media-session \
  --target test-game-runtime-prepare \
  --target test-game-runtime-prepare-sanitize \
  --target test-runtime-retirement-review \
  --target test-runtime-retirement-review-sanitize \
  --target test-cine-install \
  --target test-cine-rate \
  --target test-cine-rate-sanitize \
  --target test-build-registration \
  --target test-apple-primary-library-build \
  --target test-integration-driver
```
Observed output (`CHECK_ALL_V2_RC=0`, wall time 6m27s):
```text
RUN /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w93-114d/gates/check_all/20261207T052324Z-m3y0lw30
PASS gcc      test-apple-resource-transfer          7.53s owner=orchestrator/unassigned log=gcc-test-apple-resource-transfer.log
PASS gcc      test-audio-cleanup-retry              6.74s owner=w42-build-integration log=gcc-test-audio-cleanup-retry.log
PASS gcc      test-audio-cleanup-retry-sanitize    14.85s owner=w42-build-integration log=gcc-test-audio-cleanup-retry-sanitize.log
PASS gcc      test-audio-runtime-integration        6.53s owner=w42-build-integration log=gcc-test-audio-runtime-integration.log
PASS gcc      test-audio-runtime-integration-sanitize   14.80s owner=w42-build-integration log=gcc-test-audio-runtime-integration-sanitize.log
PASS gcc      test-owned-adapters                  53.13s owner=w41-worker-stop-binding log=gcc-test-owned-adapters.log
PASS gcc      test-primary-adapter                 23.43s owner=w42-build-integration log=gcc-test-primary-adapter.log
PASS gcc      test-primary-host                    22.63s owner=orchestrator/unassigned log=gcc-test-primary-host.log
PASS gcc      test-game-media-session              20.93s owner=w42-build-integration log=gcc-test-game-media-session.log
PASS gcc      test-game-runtime-prepare             3.23s owner=w39-runtime-quiesce log=gcc-test-game-runtime-prepare.log
PASS gcc      test-game-runtime-prepare-sanitize    6.58s owner=w39-runtime-quiesce log=gcc-test-game-runtime-prepare-sanitize.log
PASS gcc      test-runtime-retirement-review        2.32s owner=w38-runtime-review log=gcc-test-runtime-retirement-review.log
PASS gcc      test-runtime-retirement-review-sanitize    5.69s owner=w38-runtime-review log=gcc-test-runtime-retirement-review-sanitize.log
PASS gcc      test-cine-install                    11.15s owner=w42-build-integration log=gcc-test-cine-install.log
PASS gcc      test-cine-rate                        1.78s owner=w31-cine-rate log=gcc-test-cine-rate.log
PASS gcc      test-cine-rate-sanitize               3.63s owner=w31-cine-rate log=gcc-test-cine-rate-sanitize.log
PASS gcc      test-build-registration               0.47s owner=w42-build-integration log=gcc-test-build-registration.log
PASS gcc      test-apple-primary-library-build     24.53s owner=orchestrator/unassigned log=gcc-test-apple-primary-library-build.log
PASS gcc      test-integration-driver              12.01s owner=w42-build-integration log=gcc-test-integration-driver.log
PASS clang    test-audio-cleanup-retry              5.28s owner=w42-build-integration log=clang-test-audio-cleanup-retry.log
PASS clang    test-audio-cleanup-retry-sanitize     8.63s owner=w42-build-integration log=clang-test-audio-cleanup-retry-sanitize.log
PASS clang    test-audio-runtime-integration        5.18s owner=w42-build-integration log=clang-test-audio-runtime-integration.log
PASS clang    test-audio-runtime-integration-sanitize    8.69s owner=w42-build-integration log=clang-test-audio-runtime-integration-sanitize.log
PASS clang    test-owned-adapters                  33.17s owner=w41-worker-stop-binding log=clang-test-owned-adapters.log
PASS clang    test-primary-adapter                 22.88s owner=w42-build-integration log=clang-test-primary-adapter.log
PASS clang    test-game-media-session              20.56s owner=w42-build-integration log=clang-test-game-media-session.log
PASS clang    test-game-runtime-prepare             2.27s owner=w39-runtime-quiesce log=clang-test-game-runtime-prepare.log
PASS clang    test-game-runtime-prepare-sanitize    4.08s owner=w39-runtime-quiesce log=clang-test-game-runtime-prepare-sanitize.log
PASS clang    test-runtime-retirement-review        1.52s owner=w38-runtime-review log=clang-test-runtime-retirement-review.log
PASS clang    test-runtime-retirement-review-sanitize    2.82s owner=w38-runtime-review log=clang-test-runtime-retirement-review-sanitize.log
PASS clang    test-cine-install                    11.50s owner=w42-build-integration log=clang-test-cine-install.log
PASS clang    test-cine-rate                        1.43s owner=w31-cine-rate log=clang-test-cine-rate.log
PASS clang    test-cine-rate-sanitize               2.28s owner=w31-cine-rate log=clang-test-cine-rate-sanitize.log
PASS clang    test-build-registration               0.42s owner=w42-build-integration log=clang-test-build-registration.log
PASS clang    test-integration-driver              12.26s owner=w42-build-integration log=clang-test-integration-driver.log
PASS python   repo-guard                            0.12s owner=w42-build-integration log=python-repo-guard.log
RESULT 36 passed, 0 failed/incomplete; /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w93-114d/gates/check_all/20261207T052324Z-m3y0lw30/summary.tsv
```
Log warning scan (`find .../check_all/20261207T052324Z-m3y0lw30 -name '*.log' -exec grep -Hn "warning:" {} +`): zero compiler warnings (only GNU make's `-j1 forced in submake` jobserver notices inside CMake's `--parallel 1` builds).

### 3. Registration Tests (`glm_wave66`, `glm_wave75`) & `tests/astra_wave66/recipe.py` (isolated snapshot `build/w93-114d/gates/reg-snap` with `GIT_DIR`)
Observed output:
```text
=== glm_wave66 ===
ACCEPTED tests/astra_wave62/primary_host_recipe.py == sealed sha256
ACCEPTED tests/astra_wave62/primary_host_test.c == 5e26aa0 bytes == sealed sha256
ACCEPTED tests/astra_wave62/resource_transfer_recipe.py == 119e6cc bytes == sealed sha256
ACCEPTED tests/astra_wave62/resource_transfer_test.c == sealed sha256
...
RUNNER_PARITY ['test-apple-resource-transfer', 'test-primary-host']: single_pass + representatives(fixture source), not external/covered, in --list defaults, scheduled exactly once per default run
LIVE_DRIFT=[]
PASS focused registration
glm_wave66 RC=0

=== glm_wave75 ===
ACCEPTED tests/astra_wave71/apple_library_build_test.py == sealed sha256
ACCEPTED tests/astra_wave71/preflight_test.c == cfaded1 bytes == sealed sha256
ACCEPTED tests/astra_wave71/recipe.py == cfaded1 bytes == sealed sha256
...
RUNNER_PARITY ['test-apple-primary-library-build', 'test-excel-preflight']: single_pass + representatives(fixture source); ['test-excel-preflight'] in --list defaults; ['test-apple-primary-library-build'] external explicit opt-in; scheduled exactly once per run
LIVE_DRIFT=[]
PASS focused registration
glm_wave75 RC=0

=== astra_wave66 ===
PASS GCC/Clang and both ASan+UBSan lanes
INPUTS_SHA256=49d037116909892f93536408d441c2aa374dee62a0d10c640fcf2888ac99f867
OUTPUTS_SHA256=d9e05604c4b006027bb1dfb5f05576c567c7dda55f3b44c1b1dad4b1e1eb1894
FROZEN_INPUT_HASHES=OK
LIVE_DRIFT=[]
astra_wave66 RC=0
```

### 4. Extra Clang 23.1.5 Target Sweep
Command:
```sh
bash tools/check_all.sh --out-parent build/w93-114d/gates/check_all_clang23 --cc clang --jobs 3 \
  --target host --target cine --target test-gdi32-sanitize --target test-game-input-path \
  --target test-audio-async --target test-audio-adapters --target test-dispatch-integration \
  --target test-user32-cooperative-exit --target test-cine-frame-copy \
  --target test-cine-frame-session --target test-cine-surface-owner
```
Observed output (`CLANG23_EXTRA_RC=0`, wall time 14s):
```text
RESULT 12 passed, 0 failed/incomplete; /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w93-114d/gates/check_all_clang23/20261207T053100Z-8mlu9ygo/summary.tsv
```

### 5. Repo Guard & Diff Check (live worktree)
```text
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

$ python3 tools/repo_guard_test.py
Ran 11 tests in 1.033s
OK

$ git diff --check
(exit 0, no output)
```

## STATUS
DONE. All P1–P5 fixes and the P1/P2 pin cascade are landed in-tree and independently verified GREEN under both GCC 16.1.1 and Clang 23.1.5 (plain + ASan/UBSan). Zero compiler warnings remain on the live tree after root's `runtime/src/user32shim.c` fix.

## PROPOSALS
- **Unmodified remaining regressions carried from `w90-gates` (outside `w93-gates` file ownership):**
  - **P6 (R5 — orphaned `d2r_excel_*` API since `587aace6`):** owner decision on `test-excel-linkers(+san)`, `test-excel-preflight`, `test-public-headers` (`excel_compile` probe), and `runtime/src/excel_{guest_callbacks,parsed_input,preflight,schema_input}.c`.
  - **P7 (R7 — `tools/recomp/test_adapter_contracts.py`):** construct a synthetic `unknown` convention row for the 4 unknown-convention unit tests (live catalogue has 0 unknown rows after `a29ae850`).
  - **P8 (R6 — `tools/recomp/test_shift_flags.py`):** reconcile 4 stale assertions with widened `find_shr_of_fixes` (`362733db`/`e1dd5e3f`).
  - **Note on `tests/astra_wave41/test_runtime_session_recipe.py`:** adding `runtime/src/kernel32_rsrc_adapters.c` to `SOURCES` fixes the four registered `test-audio-*` lanes (`audio_recipe.py` AST-reads `SOURCES`). Its standalone historical doc/manifest unittest (not a Make target) still pins `docs/fleet/RUNTIME_SESSION_RECIPE.md` and `FROZEN_SHA256` at 35 sources; updating that historical doc is outside our ownership.
  - **Note on `platform/apple/checks/app_bootwiring_test.c`:** during the Clang 23 syntax sweep, this un-registered historical check referenced removed `struct d2r_apple_app::boot_host` / `D2R_APPLE_BOOT_REFUSED` (pre-existing API drift, not Clang 23 drift).

## NEXT
Root reviews `git diff`, commits root's `runtime/src/user32shim.c` fix together with `w93-gates`'s 18 files (P1–P5 + pin cascade + status doc), and cleans `build/w93-114d/gates/` once the round closes.
