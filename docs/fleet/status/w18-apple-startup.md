# w18-apple-startup — bounded delivery (2026-10-07)

STATUS: done for session checkpoint ownership prerequisite; Apple real PE
startup remains blocked. Read FLEET, fleet README, WAVE18, full w13-app-session
and w15-app-audio status/outboxes, current Apple launch gate and source closure.
No git writes, delegation, installations, canonical builds or aggregate gates.
Inherited dirt preserved. Audio/arena dependencies unchanged and read-only.

FILES: platform/apple/apple_session.c, platform/apple/apple_session.h,
platform/apple/checks/session_test.c, this status, own outbox. app_main.c and
app_entry_test.c unchanged. Private evidence is build/w18-apple-startup/run-nbbz2hzs/.

The documented worker-only checkpoint was callable from main or an unrelated
thread, potentially executing a live save on the wrong thread or parking the UI.
A C11 thread-local session identity now exists only during the run callback.
Checkpoint rejects NULL, main/unstarted/joined callers, unrelated guest children,
and a worker checkpointing another session, before lifecycle side effects.
It retains the existing return contract (0 rejected/stopping, 1 may continue).
It does not mistake a reused pthread ID for an active owner. Boot must still
coordinate guest children before the owning worker checkpoints.

Authored tests cover rejected calls with a pending background save: no save
consumed, no callback executed, no parking. The owning worker subsequently
saves once, parks, wakes on stop and joins. Existing natural completion, capture,
input-release, stop and optional audio contracts remain covered. New tests and
implementation were drafted privately, warning-clean under GCC and Clang before
copying to shared owned paths; publication checked against initial owned hashes.

## VERIFY — commands from repository root

```sh
sh build/w18-apple-startup/run-nbbz2hzs/verify.sh
sh build/w18-apple-startup/run-nbbz2hzs/prove-before.sh
python3 build/w18-apple-startup/run-nbbz2hzs/verify_hashes.py
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
git diff --check -- platform/apple/apple_session.c platform/apple/apple_session.h platform/apple/checks/session_test.c docs/fleet/status/w18-apple-startup.md docs/fleet/outbox/w18-apple-startup.md
```

verify.sh creates unique outputs and builds ONLY d2r-session-check and
 d2r-session-audio-check with their frozen dependencies. One nice10 compiler at
any time, --parallel 1, C11 -Wall -Wextra -Werror, Debug assertions. GCC then
Clang then Clang ASan/UBSan (no recovery; leak detection). Focused CTest timeout
15 seconds; no aggregate make gates. Existing installed SDL3 and private CMake;
no SDL downloads. Frozen source-sha256.json/tested-sha256.json cover inputs;
verify-jaj8Rp contains actual compiler/config/test logs; verify.log captures:

```text
MODE: gcc
100% tests passed, 0 tests failed out of 2
MODE: clang
100% tests passed, 0 tests failed out of 2
MODE: asan
100% tests passed, 0 tests failed out of 2
[each mode, standalone test]
apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards, checkpoint owner isolation)
```

prove-before.sh links the new authored regression against the retained inherited
apple_session.c and the same frozen GCC dependencies. Real output (full path
and shell abort diagnostic retained in prove-before.log):

```text
regression-before: .../work/platform/apple/checks/session_test.c:101: main: Assertion `!d2r_apple_session_checkpoint(s)' failed.
timeout: the monitored command dumped core
pre-fix exit: 134 (expected assertion rejection)
```

Core files disabled via ulimit -c 0; assertion failure is expected proof, not a
remaining failure. The check script exits 0 only for the expected exit status.

```text
Published implementation matches GCC/Clang/sanitizer tested snapshot: 3/3
apple source validation: PASS (58 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
[owned whitespace check: exit 0, no output]
```

## Current source drift and unsupported behavior

At publication/hash verification, current source differs from snapshot at:
platform/host/boot_probe.c; runtime/include/d2r/{pe_image,misc_adapters,seh}.h;
runtime/src/{pe_image,pe_image_test,misc_adapters,seh,seh_test}.c.
In particular pe_image.c/header belong to the configured d2rcore dependency;
latest changes there were NOT compiled in this package. The snapshot contains
additional unbuilt files too. Root/w18-build owns aggregate current closure
verification. Frozen reruns are not evidence for subsequent live peer edits.

No app entry, Objective-C, Apple SDK, signing, Metal, macOS/iOS device, native
game startup, game save/audio or guest-wide suspend execution claim. The existing
D2R_APPLE_GAME launch fatal gate is untouched. Callback must return normally;
forced thread cancellation/pthread_exit recovery is not supplied. Direct access
to the lower-level lifecycle gate still relies on its caller contract. The
session guard neither drains guest input releases nor coordinates guest children,
serializes live saves, supplies PE startup, or resolves forced termination.

User-provided boot baseline (not rerun here) remains main menu, hero creation,
335-byte initial save, followed by D2.LNG resource failure. Boot/canonical archive,
misc adapters and PE loader remain w17-world-owned. This delivery does not
resolve that resource-loading failure or enable Apple launch.

PROPOSALS: root/w18-build revalidate current compiled PE dependency drift;
w17-world must call session checkpoint only from its active run callback after
coordinating all guest children. No build registration changes needed: existing
apple-session-coordination target runs the new tests.

NEXT: boot-owned PE/MPQ/adapter startup plus verified guest-wide release-drained
pause/save/stop boundaries, followed by native Apple SDK/device verification.

## READY TO COMMIT — exact list

- platform/apple/apple_session.c
- platform/apple/apple_session.h
- platform/apple/checks/session_test.c
- docs/fleet/status/w18-apple-startup.md
- docs/fleet/outbox/w18-apple-startup.md

Rerun the VERIFY commands above. This three-code-file delta depends on inherited
w13 session and w15 audio packages; their READY claims are not replaced. Root
owns accepting inherited untracked files and combined dependency closure.
