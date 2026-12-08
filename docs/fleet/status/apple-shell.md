# apple-shell — wave11 terminal delivery

Completed bounded deliverable: inherited native shell/build/import/control source
package made reviewable with tested portable app-entry closure. Preserved inherited
work. No git writes, peer edits, extra agents, actual-game boot, or system installs.

New wave11 changes: actual app callbacks now executable under a fake native
platform; coalesced background transitions avoid duplicate/stale native audio
activation; quit still stops lifecycle after queue overflow. Single compiler job
in translated CMake and frozen fleet runner; runner records drift. Source validator
no longer requires optional build/priv directories in a source snapshot. Replaced
stale synthetic-app documentation with implemented boundaries and exact gaps.

Verification snapshot: build/apple-shell-wave11/closure-24mhj6kf/work.
Manifest: ../inherited-sha256.json; live comparison: ../drift.json.
GCC/Clang configured Debug, C11 -Wall -Wextra -Werror, SDL 3.4.16,
D2R_APPLE_FFMPEG=ON and installed dependencies. No downloads.

Exact commands run (from repository root):
```sh
nice -n 10 build/apple-shell/tools-venv/bin/cmake -S build/apple-shell-wave11/closure-24mhj6kf/work/platform/apple -B build/apple-shell-wave11/closure-24mhj6kf/gcc -DD2R_APPLE_BUILD_SHELL_CHECK=ON -DD2R_SDL3_PROVIDER=find_package -DD2R_APPLE_FFMPEG=ON -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug
nice -n 10 build/apple-shell/tools-venv/bin/cmake --build build/apple-shell-wave11/closure-24mhj6kf/gcc --parallel 1
nice -n 10 build/apple-shell/tools-venv/bin/ctest --test-dir build/apple-shell-wave11/closure-24mhj6kf/gcc --output-on-failure
# Repeated with /clang output and -DCMAKE_C_COMPILER=clang.
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
```
Actual output for EACH compiler:
`100% tests passed, 0 tests failed out of 11`.
Validator: `apple source validation: PASS (47 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)`.
Guard: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Build/test logs: ../{gcc,clang}-{config,build,test}.log.

Required broader frozen gate:
```sh
nice -n 10 timeout 300 make -C build/apple-shell-wave11/closure-24mhj6kf/work -j1 poc test runtime CC=gcc 'CFLAGS=-std=c11 -O0 -g -Wall -Wextra -Werror'
```
It completed with `make: *** [Makefile:71: runtime] Error 2`.
`FAIL tests/claude_wave4/kernel32_sync_test.c:362: nt == 27`, then bounds
failures/segfault; `FAIL tests/glm_wave1/files_adapter_test.c:278: ns == sizeof expected / sizeof expected[0]`.
Other runtime modules continued; final winshim passed. This is not a green fleet
gate. Full log ../fleet-gcc.log. No compiler/probe process from this run remains.

Hash drift: 18 peer files changed since snapshot, including cpu.h, winshim.c,
mixer.c, both stale test files, run_boot.py and boot_probe.c. Therefore this
snapshot neither validates nor rejects newer owner fixes. Apple C/CMake published
files match tested snapshot; docs/status changed intentionally. Root must freeze
current dependency closure for final acceptance rather than trust live reruns.

Limitations: no Xcode/Apple SDK on Linux. Native Objective-C, Metal, SDK linkage,
CPack DMG, sandbox/signing, device memory and real lifecycle/audio are unverified.
No reusable win-ui session/virtual-input API was published at checkpoint. Game
launch stays configuration-blocked; controls have no guest sink; save reports
unavailable; audio/TCP peer hooks are documented, not initialized by the shell.
Optional generated game library not built here; no actual-game/menu claim.
Prior outbox requests/findings preserved; README protocol requests appended.

Next concrete step: win-ui publishes the owned session/input seam, then wire
Apple controls, renderer/lifecycle and existing audio/socket hooks to it. Root
reruns the frozen aggregate after adapter-test updates; an Apple host must then
compile/sign/exercise the native platform path before a device claim.

READY TO COMMIT (source package; native/game execution limitations above):
- docs/THIRD_PARTY.md
- docs/fleet/outbox/apple-shell.md
- docs/fleet/status/apple-shell.md
- docs/platform/apple.md
- platform/apple/CMakeLists.txt
- platform/apple/app_main.c
- platform/apple/apple_arena.c
- platform/apple/apple_arena.h
- platform/apple/apple_assets.c
- platform/apple/apple_assets.h
- platform/apple/apple_controls.c
- platform/apple/apple_controls.h
- platform/apple/apple_input_sdl.c
- platform/apple/apple_input_sdl.h
- platform/apple/apple_lifecycle.c
- platform/apple/apple_lifecycle.h
- platform/apple/apple_platform.h
- platform/apple/apple_platform.m
- platform/apple/checks/app_entry_test.c
- platform/apple/checks/arena_check.c
- platform/apple/checks/assets_check.c
- platform/apple/checks/assets_test.py
- platform/apple/checks/controls_test.c
- platform/apple/checks/fleet_check.py
- platform/apple/checks/game_link_check.c
- platform/apple/checks/lifecycle_test.c
- platform/apple/checks/sdl_controls_test.c
- platform/apple/checks/validate.py
- platform/apple/cmake/AbyssBuild.cmake
- platform/apple/cmake/AppleMedia.cmake
- platform/apple/cmake/TranslatedGame.cmake
- platform/apple/cmake/game_identity.h.in
- platform/apple/display_check.c
- platform/apple/entitlements-macos.plist
- platform/apple/ios/Info.plist
- platform/apple/ios/entitlements.plist.in
- platform/apple/licenses/AbyssEngine-MIT.txt
- platform/apple/macos/Info.plist

READY TO COMMIT verification commands (root; no live broad tests during edits):
```sh
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
nice -n 10 build/apple-shell/tools-venv/bin/ctest --test-dir build/apple-shell-wave11/closure-24mhj6kf/gcc --output-on-failure
nice -n 10 build/apple-shell/tools-venv/bin/ctest --test-dir build/apple-shell-wave11/closure-24mhj6kf/clang --output-on-failure
# For changed dependencies: create a fresh private snapshot, run the exact
# configure/build/CTest commands above sequentially for GCC and Clang, then
# run make -j1 poc test runtime there. Existing binaries prove frozen inputs only.
```
