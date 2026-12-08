# w12-apple — terminal bounded delivery

STATUS: input adapter complete; actual game/session and Apple SDK execution
remain blocked. Inherited dirty changes and predecessor status/outbox preserved.
No git writes, new agents, installs, actual boot, canonical output, external
messages, watchers or broad build-steward gate duplication.

Implemented a main-thread borrowed USER32 input adapter and wired it into the
portable app control sink. It forwards accepted virtual pointer/key snapshots,
rejects unattached input for retry, supports one attachment, services host/control
retries even in background, and cancels controls plus host held state. App remains
unattached without guest startup. No runtime/global backend is installed by this
adapter; no second SDL consumer. CMake links existing host input implementation.

Added actual USER32 queue/backend regression for attachment, held-state before
queue dequeue, touch guest coordinates + Shift wParam, merged touch/controller
holds, queue saturation press retry and cancel/release retry. Existing app-entry
mock tests pass. New C and modified app/CMake were drafted privately and passed
both compilers before publication. Initial private snapshot omitted tools/mpq.py;
added its frozen copy/hash and reran both complete suites successfully.

VERIFY (from repository root):
```sh
sh build/w12-apple/input-1/verify.sh
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
git diff --check -- platform/apple docs/platform/apple.md
build/w12-apple/input-1/gcc/d2r-user32-controls-check
```
Actual output:
```text
GCC:   100% tests passed, 0 tests failed out of 12
Clang: 100% tests passed, 0 tests failed out of 12
apple source validation: PASS (50 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
[git diff --check: exit 0, no output]
apple USER32 controls: PASS (attach, held state, touch/modifiers, merged sources, saturation retry, cancel)
```
The script sequentially configures/builds/tests GCC then Clang, `nice -n 10`,
`--parallel 1`, Debug, C11 Wall/Wextra/Werror, SDL find_package, FFmpeg ON.
Exact expanded CMake commands are in verify.sh. Logs:
`build/w12-apple/input-1/{gcc,clang}-{config,build,test}.log`.
Frozen sources: `build/w12-apple/input-1/work`.
Inherited manifest: `source-sha256.json`; delivered-source manifest:
`published-sha256.json`; peer drift: `drift.json` in that same run directory.
At publication drift was runtime/src/{fp80.c,dsound_adapters.c,crt_native_test.c}
and runtime/include/d2r/{fp80.h,dsound_adapters.h}. No owned source drift.
This validates frozen inputs, not newer live peer changes or global acceptance.

## READY TO COMMIT — exact wave12 delta

- platform/apple/apple_user32_input.c
- platform/apple/apple_user32_input.h
- platform/apple/checks/user32_controls_test.c
- platform/apple/CMakeLists.txt
- platform/apple/app_main.c
- docs/platform/apple.md
- docs/fleet/status/w12-apple.md
- docs/fleet/outbox/w12-apple.md

The inherited Apple package remains required (see apple-shell predecessor READY
list, excluding its docs/THIRD_PARTY.md ownership). This delta depends on ready
win-ui virtual-input C/header and USER32 async backend package. Root alone stages
and commits. Source checks above should be rerun; changed peer dependencies
require a fresh frozen closure. Build artifacts are ignored, never stage them.

Remaining blockers/proposals: w12-session capture/presentation API was still in
progress at this checkpoint; its outbox explicitly excludes PE/MPQ/runtime/save
startup. Boot/session owner must supply startup, input host ownership and all-worker
pause/save/stop participation. Keep guest draining while saturated releases retry;
a cancellation call is not an all-worker pause fence. Agree one service owner and
physical/virtual same-key ownership policy before routing hardware input. App
currently has no guest or physical input forwarding; launch gate stays closed.
T3 device_list returned “Device support is off.” No Apple SDK/native Objective-C,
Metal, signing, device, gameplay, multiplayer or determinism execution evidence.

NEXT: wire the ready borrowed host into boot/session startup, consume session
producer-captured frames on main and establish all-worker lifecycle sequencing;
then compile/exercise the native package on an Apple host. No indefinite waiting
or speculative peer API calls in this bounded delivery.
