# w13-app-session — terminal bounded delivery (2026-10-07)

STATUS: portable session/input/lifecycle integration complete; real Apple game
launch remains blocked. Read full w12-session and w12-apple status/outbox and
apple-shell history. Preserved inherited dirty work. No git writes, peer edits,
agents, installs, schedules/watchers, external messages, actual boot or canonical
build. Reserved aggregate gate not duplicated; root retains acceptance/commits.

Implemented apple_session.{c,h}: composes game_session CPU capture/main-thread
presentation, existing cooperative lifecycle and borrowed USER32 controls.
One-shot start attaches input before worker creation and rolls back on failure;
main pump always services input, including background without presentation.
Stop cancels input, stops frame publication and wakes the pause gate. Main polls
join, detaches host after worker/children finish, then destroys resources. Wrong
thread main operations reject before side effects. Borrowed runtime host must
outlive successful join; worker must not free it during its cleanup.

Actual app_main creates the coordinator, pumps frames on main, preserves the
guest display between frames, and polls join on quit. No guest start callback or
host is fabricated. Unexpected forced AppQuit while worker is live reports and
retains resources, rather than freeing under the worker; real termination policy
remains boot/platform work. Updated CMake gate now names runtime startup and
verified guest-wide safe points, rather than the already-delivered frame API.

All C/CMake edits drafted in build/w13-app-session/run1/work and compiled/tested
with GCC and Clang before copying to owned source paths. Tests include real
USER32 queue/backend, synthetic destination, worker save/park/stop, release
saturation/retry before parking, natural completion, one-shot and thread guards.

## READY TO COMMIT — exact wave13 delta

- platform/apple/apple_session.c
- platform/apple/apple_session.h
- platform/apple/checks/session_test.c
- platform/apple/CMakeLists.txt
- platform/apple/app_main.c
- docs/platform/apple.md
- docs/fleet/status/w13-app-session.md
- docs/fleet/outbox/w13-app-session.md

Depends on inherited w12-session frame package, w12-apple input package and
apple-shell controls/lifecycle/runtime source closure. These existing packages
remain unchanged by this delivery; their prior READY lists and acceptance limits
are not replaced. No docs/THIRD_PARTY.md edits.

## Exact verification commands (repository root)

```sh
sh build/w13-app-session/run1/verify.sh > build/w13-app-session/run1/verify.log 2>&1
cat build/w13-app-session/run1/verify.log
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
git diff --check -- platform/apple docs/platform/apple.md docs/fleet/status/w13-app-session.md docs/fleet/outbox/w13-app-session.md
```

verify.sh sequentially configures/builds/tests frozen Apple CMake using installed
SDL find_package and FFmpeg ON, Debug C11 Wall/Wextra/Werror, nice -n 10,
--parallel 1 for GCC then Clang. Each CTest invocation has --timeout 30 (new
coordination test additionally has TIMEOUT 15 and bounded worker waits).
It also compiles/runs frozen game_session.c + game_session_test.c per compiler
with -std=c11 -O0 -g -Wall -Wextra -Werror -pedantic -pthread. Finally builds only
d2r-session-check with Clang ASan+UBSan, no recovery, leak detection enabled.
Full commands are in verify.sh; outputs in {gcc,clang,asan}-{config,build}.log,
{gcc,clang}-test.log and verify.log. Actual results:

```text
GCC:   100% tests passed, 0 tests failed out of 13
Clang: 100% tests passed, 0 tests failed out of 13
[standalone frame test, each compiler]
session: ownership, copy, coalescing, retry, pitch, resize, invalid upload, stop PASS
session: 2000 threaded frames coherent, main-thread callbacks, cooperative join PASS
[Clang ASan/UBSan + leak detection]
apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards)
apple source validation: PASS (53 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
[owned git diff --check: exit 0, no output]
```

Evidence directory build/w13-app-session/run1 contains source-sha256.json
(inherited 169-file snapshot), published-sha256.json (exact tested implementation
plus final docs), and drift.json. Only intentional owned CMake/app_main drift;
five peer drift files at publication: platform/host/boot_probe.c,
runtime/include/d2r/d2gfx_driver.h, runtime/src/d2gfx_driver.c,
runtime/src/d2gfx_driver_test.c, runtime/src/d2s_test.c. None is compiled by this
portable verification. Newest live peer behavior is not claimed verified.

## Limits / next blocker

Boot must prepare the borrowed PUSHED USER32 host and supply runtime PE/MPQ/
adapter init/run/cleanup, serialized capture placement and all-guest-worker
release-drained pause/save/stop boundaries. Background may request the gate
before main cancels controls; calling checkpoint without that boot-owned barrier
can park too early. A tested one-worker gate is not coordinated game suspension.
Real save callback, audio integration, hardware/virtual input sharing and forced
platform termination remain open. Input cancellation/queue admission alone is
not proof the game consumed releases. Native D2Gfx zero-handle observation from
predecessor is assigned w13-gfx; this package does not claim its resolution.
No Apple SDK, Objective-C, Metal, signing, device, actual game launch, gameplay,
network or numerical-determinism execution claim. Keep launch gate closed.

NEXT: w12-boot consumes exact init/run/checkpoint/stop seam in docs/platform/apple.md
and this outbox, proves runtime-wide lifecycle boundaries, then Apple host builds
and exercises native SDK/device path. Root verifies accepted dependency closure.
