# w22-apple-cmake — CMake registration complete (2026-10-07)

STATUS: done. Implemented the exact default-OFF resource-target registration
proposal from outbox/w21-apple-resources.md and the optional Linux join-counter
instrumentation proposal from docs/fleet/outbox/w19-apple-completion.md, both in
the owned platform/apple files. Read docs/FLEET.md, docs/fleet/README.md,
docs/FLEET_WAVE22.md, full w21-apple-resources status/outbox and w19
apple-completion status/outbox first; exact wrapper support confirmed in
checks/resources_test.c (D2R_RESOURCE_TEST_WRAP, exact 8/12 counts),
checks/session_test.c and checks/app_entry_test.c (D2R_TEST_JOIN_WRAP exact
count asserts) before enabling anything.

FILES: platform/apple/CMakeLists.txt (three additions only), platform/apple/README.md,
plus own status/outbox and private build/w22-apple-cmake/ evidence. No other
file touched; all inherited working-tree dirt preserved; no git writes, no
installs (used the existing build/apple-shell/tools-venv cmake 3.31.6), no app
or game startup (synthetic check binaries only), no delegation, no schedules,
no shared outputs (unique run dirs, nice -n 10, --parallel 2, one compiler at
a time). No game bytes or decompiled code tracked; repo_guard stays clean.

Implementation (platform/apple/CMakeLists.txt):
1. D2R_APPLE_BUILD_RESOURCES option (default OFF) with the proposal's exact
   guard: FATAL_ERROR "Resource preparation requires D2R_APPLE_BUILD_MPQ=ON".
   Registers d2rapple_resources (links d2rapple_assets + d2rcore, both already
   defined above; placed after the existing checks block so add_test always
   follows enable_testing(), per the proposal's ordering note) and the focused
   d2r-resources-check with the Linux --wrap=d2r_mem_reserve/--wrap=d2r_mem_destroy
   definitions and the apple-resource-preparation test writing fixtures under
   CMAKE_CURRENT_BINARY_DIR. Placement is before the core-only early return and
   before the AppleMedia/TranslatedGame includes; nothing links it into
   app_main.
2. Join-wrap instrumentation exactly as proposed: on Linux only,
   D2R_TEST_JOIN_WRAP=1 + -Wl,--wrap=pthread_join for d2r-session-check and
   d2r-app-entry-check. d2r-session-audio-check keeps its existing
   D2R_TEST_PTHREAD_WRAP/pthread_create wrap only (verified in source and by
   nm: no __wrap_pthread_join in the audio check binary).
3. Preserved unchanged: the D2R_APPLE_GAME Apple launch fatal gate, the Apple
   app D2R_APPLE_BUILD_MPQ requirement, both existing OFF synthetic configs,
   and every other option default.

VERIFY (repository root; private cmake, unique outputs per invocation):

```sh
sh build/w22-apple-cmake/verify_cmake.sh
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
git diff --check -- platform/apple/CMakeLists.txt platform/apple/README.md
```

Actual output (run build/w22-apple-cmake/run-brhOOr):

```text
== A: gcc default (resources OFF, mpq ON) == 0 resource references; 5/5 pass
== B: gcc resources ON == 6/6 pass incl.
  6/6 Test #6: apple-resource-preparation .......   Passed
== C: clang resources ON == 6/6 pass incl. apple-resource-preparation
== D: resources ON + MPQ OFF must fail ==
CMake Error at CMakeLists.txt:141 (message):
  Resource preparation requires D2R_APPLE_BUILD_MPQ=ON
== E: gcc resources OFF + mpq OFF == 3/3 pass (core/arena/lifecycle only)
== F: gcc join-wrap lane == 100% tests passed, 0 tests failed out of 3
== F: clang join-wrap lane == 100% tests passed, 0 tests failed out of 3
apple source validation: PASS (60 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Direct binary evidence (same run): b-gcc/d2r-resources-check exports
__wrap_d2r_mem_reserve/__wrap_d2r_mem_destroy; f-gcc and f-clang
d2r-session-check and d2r-app-entry-check export __wrap_pthread_join and print
the conditional exact-count PASS lines on direct run ("...completion
poll/result, single join)" / "...single join, running shutdown)"); the audio
check exports none. The resource test's mkdtemp fixture dir is removed on
success; no leftovers in the binary dir. Default config A has no
d2r-resources-check target and no apple-resource-preparation test.

Honest limits: Linux-only validation with the installed private cmake venv
(3.31.6), GCC 16.1.1 and Clang 22.1.8; no Apple SDK/Xcode/macOS or iOS
configure, build, signing, Metal or device run; the D2R_APPLE_GAME fatal gate
is preserved by source and its guard path verified textually, not executed
(it is unreachable on Linux by design). D2R_APPLE_GAME=ON translated-game
linkage not exercised (needs private generated shards; out of scope). No
aggregate make poc/test/runtime run — that acceptance stays with the active
aggregate owner per FLEET_WAVE22; impact on it should be nil because default
configs are unchanged, and the join-wrap targets live in the shell-check lane
the Makefile lanes do not build.

PROPOSALS: none outstanding. Changed-CMake hash report for the aggregate owner
is in outbox/w22-apple-cmake.md.
NEXT: aggregate owner records the new CMake hash at its next frozen snapshot;
future Apple boot owner still owns any resource-module consumer (never linked
into app_main here).

## READY TO COMMIT — exact list

- platform/apple/CMakeLists.txt
- platform/apple/README.md
- docs/fleet/status/w22-apple-cmake.md
- outbox/w22-apple-cmake.md

Rerun the VERIFY commands above. build/w22-apple-cmake/ evidence is private
and gitignored; do not commit it.
