# W71 Apple primary-host library build

2026-10-08 — w71-apple-library-build — implementation complete, Linux verified.

`platform/apple/CMakeLists.txt` is the actual standalone Apple CMake owner;
there is no root CMakeLists.txt. Read FLEET.md, fleet/README.md, commit c16a41c,
W68_APPLE_HOST_REVIEW.md, the current CMake modules and W62/W66 authored recipes.
No applicable AGENTS.md was found. Root alone commits.

## Change

Added default-OFF `D2R_APPLE_BUILD_PRIMARY_HOST`. It requires
`D2R_APPLE_BUILD_RESOURCES=ON` (which already requires MPQ), plus SDL3.
`d2rgame_primary_host` owns game_primary_host.c, game_primary.c, game_runtime.c,
game_runtime_session.c, game_audio_binding.c and their missing runtime adapters.
It publicly links the existing `d2rapple_session` target. Existing core, SDL,
controls, lifecycle, session, mixer and dsound objects are reused, not compiled
again. `d2rapple_primary_host` owns apple_primary_host.c and publicly links
`d2rgame_primary_host` and `d2rapple_resources`. The graph has no dependency cycle.

The primary-host opt-in can reach SDL/library setup in CORE_ONLY mode, then
returns before any display/app entrypoint targets. With the opt-in OFF, the
existing early core-only return remains effective. Enabling these libraries
does not link them into app_main or enable the translated game. The
D2R_APPLE_GAME OFF default and entire fatal Apple launch gate are byte-identical
to c16a41c. Neither primary-host source was previously registered.

No production C, existing tests/recipes, Makefile or tools/check_all were changed.
No git writes, nested agents, schedules, binary analysis, exports, boots or game
activation. The narrow library task supersedes FLEET's generic aggregate-build
instruction; make poc/test/runtime was not run.

## Verification and retained evidence

Run from repository root (all exited zero):

```sh
nice -n 10 timeout 850 python3 tests/astra_wave71/apple_library_build_test.py > build/w71-apple-library-build/verify.log 2>&1
nice -n 10 timeout 30 python3 build/w71-apple-library-build/audit.py > build/w71-apple-library-build/audit.log 2>&1
nice -n 10 timeout 30 python3 tools/repo_guard.py tree > build/w71-apple-library-build/repo-guard.log 2>&1
```

Successful unique evidence root: `build/w71-apple-library-build/verify-yshz3lws/`.
The new test freezes its repository inputs before building, checks W68-accepted
bridge/resource/host and W66 fixture hashes, records commands with complete
stdout/stderr, and verifies frozen/live drift at completion. `inputs.json`,
`generated.json`, `outputs.json`, `commands.json`, per-command logs, source-owner
maps and CMake file-API replies remain there. Inputs manifest SHA256:
`a6f1958de547ea3af8d674e8955d2aa6106820acaad9f1809753023c3e9ad25b`.
Tools/system headers/installed SDL3, zlib and bzip2 are not frozen.

Exact successful standalone library configure/build commands, using the retained
private snapshot (repeat for cc=gcc and cc=clang; the test ran them serially):

```sh
R="$PWD/build/w71-apple-library-build/verify-yshz3lws"
cc=gcc
nice -n 10 cmake -S "$R/source/platform/apple" -B "$R/$cc-libraries" -G 'Unix Makefiles' -DCMAKE_C_COMPILER="$cc" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DD2R_APPLE_CORE_ONLY=ON -DD2R_APPLE_BUILD_CHECKS=OFF -DD2R_APPLE_BUILD_SHELL_CHECK=OFF -DD2R_APPLE_GAME=OFF -DD2R_APPLE_FFMPEG=OFF -DD2R_APPLE_BUILD_PRIMARY_HOST=ON -DD2R_APPLE_BUILD_RESOURCES=ON -DD2R_APPLE_BUILD_MPQ=ON -DD2R_SDL3_PROVIDER=find_package
nice -n 10 cmake --build "$R/$cc-libraries" --target d2rapple_primary_host --parallel 1
```

The test enforces 180-second per-command bounds (35 seconds for the authored
fixture). Both compilers use the existing C11, Wall/Wextra/Werror settings.
Actual build output, both compiler lanes:

```text
[100%] Linking C static library libd2rapple_primary_host.a
[100%] Built target d2rapple_primary_host
```

The standalone file-API graph contains only static libraries, with exactly one
owner for every C translation unit. The default-off, archive-disabled core also
builds. Missing resources and missing MPQ fail configure with the intended
messages (these two exit-1 commands are expected successes of negative tests).

A separate private CMake consumer uses the unmodified W66 fixture, links only
`d2rapple_primary_host`, and inherits all production include/link dependencies.
Its GNU wrap flags and authored PE/archive/header generation match W66; no
production source list is repeated in that consumer. All 14 scenarios run on
GCC and Clang. This checks real transitive executable linkage, not merely archive
creation. Actual output excerpts:

```text
PASS default-off core libraries; missing resources/MPQ rejected
gcc: PASS library-only graph, unique source ownership, transitive consumer link
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
PASS 14 Apple move/primary host scenarios; real joins and exactly-once image/arena release
clang: PASS library-only graph, unique source ownership, transitive consumer link
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
PASS 14 Apple move/primary host scenarios; real joins and exactly-once image/arena release
PASS Apple SDK/device builds unavailable on Linux; no app/game targets built or launched
INPUTS_SHA256=a6f1958de547ea3af8d674e8955d2aa6106820acaad9f1809753023c3e9ad25b
FROZEN_INPUT_HASHES=OK
LIVE_DRIFT=[]
```

Final audit/guard output:

```text
PASS 18 recorded commands; two expected configure refusals; builds warning-free
PASS GCC/Clang: 14 authored scenarios each
PASS frozen inputs, generated fixtures, log hashes; LIVE_DRIFT=[]
PASS D2R_APPLE_GAME default and full launch gate byte-identical to c16a41c
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Initial test run `verify-y6rdro8k` stopped at a test-only relative file-API path
handling error, before the new libraries built. Corrected path normalization;
the fresh run above passed. A private audit initially miscounted recorded
commands (17 vs 18); corrected and rerun. Neither failure required production
changes. No sanitizers were rerun; W68 sanitizer evidence remains separate.

## Apple follow-up (not executed)

Linux does not provide Apple SDK/device build evidence. On a macOS host with
SDK-compatible SDL3-static, zlib and bzip2 packages, use a fresh private directory:

```sh
cmake -S platform/apple -B build/w71-apple-library-build/native-macos -G Ninja -DCMAKE_OSX_ARCHITECTURES=arm64 -DD2R_APPLE_CORE_ONLY=ON -DD2R_APPLE_BUILD_CHECKS=OFF -DD2R_APPLE_BUILD_SHELL_CHECK=OFF -DD2R_APPLE_GAME=OFF -DD2R_APPLE_FFMPEG=OFF -DD2R_APPLE_BUILD_PRIMARY_HOST=ON -DD2R_APPLE_BUILD_RESOURCES=ON -DD2R_APPLE_BUILD_MPQ=ON -DD2R_SDL3_PROVIDER=find_package -DCMAKE_PREFIX_PATH=/absolute/sdk-compatible/dependencies
nice -n 10 cmake --build build/w71-apple-library-build/native-macos --target d2rapple_primary_host --parallel 1
```

An iOS library build additionally needs its Apple toolchain/sysroot and
SDK-specific dependency packages. No iOS build, signing, app launch or general
translated-game admission is claimed. Existing production portability gaps,
if any, require separate owner changes.

FILES: platform/apple/CMakeLists.txt; tests/astra_wave71/apple_library_build_test.py;
this report; own status/outbox; private build/w71-apple-library-build evidence.
VERIFY: commands and actual excerpts above; complete command/output records retained.
STATUS: done for opt-in library integration and Linux authored verification.
PROPOSALS: GLM may register the new Python test in its runner; no runner edit here.
NEXT: root review/commit, then SDK-native library-only verification with Apple dependencies.
