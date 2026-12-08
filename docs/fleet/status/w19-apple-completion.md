# w19-apple-completion — bounded delivery (2026-10-07)

STATUS: done for portable main-thread completion detection/reaping and result
reporting. Real Apple game startup remains disabled. Fleet/WAVE19 and complete
w18-apple-startup and w15-app-audio status/outboxes read. Inherited dirt preserved;
no git writes, delegation, installs, schedules, canonical builds or game bytes.

FILES: the exact seven-file READY list below. Private evidence and frozen inputs:
`build/w19-apple-completion/run-3hld07wp/`.

`d2r_apple_session_poll_completion` distinguishes unstarted/running (0) from a
completed, joined callback (1), rejects wrong thread/NULL (-1), and writes the
callback result only on 1. It delegates to the existing idempotent join path:
guest join precedes audio close/join and input detachment. Repeated polls retain
the result and do not repeat the pthread join. No lifecycle stop is requested by
natural completion. Existing active-run-callback TLS checkpoint ownership remains
unchanged, including rejection of main, unrelated child and cross-session calls.

AppIterate now polls during foreground and background iterations, records the
result, resets native playing state and logs/displays completion once. The shell
stays open after natural completion; nonzero callback results become SDL failure
on eventual quit. Shutdown reads completion after successful join so a worker
finishing between main operations cannot lose its result. Unstarted shell
iterations retain the existing import/status message and normal quit behavior.
No production start call or runtime/arena cleanup handoff was invented.

Authored session tests cover unstarted/busy/wrong-thread result preservation,
negative natural result, repeated poll/join and stop-after-completion. App tests
include a renamed copy of actual app_main.c callbacks to access private state
without a production injection API (normal callbacks also compile in the target).
They start an authored callback and verify foreground success, background error,
one notification, detachment before quit, error persistence through shutdown,
and quit while a worker is still running. Private Linux linker wrappers count
actual pthread joins: exactly one through repeated polling and shutdown. Existing
session audio checks still cover output rollback, pause OR and post-guest close.

## VERIFY

From repository root:

```sh
sh build/w19-apple-completion/run-3hld07wp/verify.sh
sh build/w19-apple-completion/run-3hld07wp/prove-before.sh
python3 build/w19-apple-completion/run-3hld07wp/verify_hashes.py
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
git diff --check -- platform/apple/app_main.c platform/apple/apple_session.c platform/apple/apple_session.h platform/apple/checks/app_entry_test.c platform/apple/checks/session_test.c docs/fleet/status/w19-apple-completion.md docs/fleet/outbox/w19-apple-completion.md
```

verify.sh creates unique outputs and compiles only d2r-session-check,
d2r-session-audio-check and d2r-app-entry-check, sequentially with one nice10
compiler and --parallel 1. GCC then Clang then Clang ASan/UBSan with leak detection
and no sanitizer recovery; C11 -Wall -Wextra -Werror, Debug assertions. Installed
SDL3 only; no downloads. Frozen current dependency inputs were copied before
editing. Drafts passed GCC/Clang before publication; final shutdown refinement
also passed all modes before publication. Final log: verify-final.log.

Actual output (each mode's 3 tests are session audio, coordination and app entry):

```text
MODE: gcc
100% tests passed, 0 tests failed out of 3
MODE: clang
100% tests passed, 0 tests failed out of 3
MODE: asan
100% tests passed, 0 tests failed out of 3
apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards, checkpoint owner isolation, completion poll/result, single join)
```

The private baseline fixture uses inherited app_main.c with a focused attachment
assertion after repeated main iterations; it intentionally avoids referencing the
new app fields. It demonstrates the old no-reap behavior rather than claiming
the full new fixture compiles against the old app. prove-before.log records:

```text
completion_case: Assertion `!app->guest_input.host' failed.
timeout: the monitored command dumped core
pre-fix exit: 134 (expected assertion rejection)
```

Core files disabled with ulimit -c 0. Script succeeds only on expected exit 134.
Other actual verification output:

```text
Published implementation matches GCC/Clang/sanitizer tested snapshot: 5/5
Peer source drift since freeze: runtime/src/winshim.c, runtime/include/d2r/winshim.h
apple source validation: PASS (58 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Owned whitespace check exits 0 with no output. source-sha256.json,
tested-sha256.json and published-sha256.json record initial, tested and published
inputs. Private frozen CMake adds D2R_TEST_JOIN_WRAP and --wrap=pthread_join for
the two authored fixtures; shared CMake is unchanged. Normal targets retain all
behavioral assertions without that optional counter. Freeze/hash reports do not
establish acceptance of future peer edits. Final hash check found peer drift in
runtime/src/winshim.c and runtime/include/d2r/winshim.h (current asynchronous
preflight lane). Those are compiled dependencies; this package tested the frozen
pre-edit versions, not those later changes. Aggregate checks remain w18-build's.

## Limits / proposals / next

No Apple SDK, Objective-C, Metal, signing, macOS/iOS device, native game launch,
real game save/audio, world or multiplayer proof. D2R_APPLE_GAME's fatal launch
gate is unchanged. Caller still owns guest-wide release-drained safe points,
guest-child joins and post-join arena/host/DirectSound teardown. Audio close may
wait for in-flight callbacks; no forced cancellation recovery or new forced
termination policy. Reported native boot reaches initial save then D2.LNG
failure; this task neither reruns nor resolves it.

PROPOSALS: w18-build may enable the optional Linux pthread_join wrapper in the
shared CMake targets; exact proposal is in own outbox. No cross-owner edit is
required for normal regression registration.

NEXT: root/w18-build verify the combined current closure; boot owner supplies
supported startup and guest-wide lifecycle coordination before native Apple
SDK/device validation and any launch enablement.

## READY TO COMMIT — exact list

- platform/apple/app_main.c
- platform/apple/apple_session.c
- platform/apple/apple_session.h
- platform/apple/checks/app_entry_test.c
- platform/apple/checks/session_test.c
- docs/fleet/status/w19-apple-completion.md
- docs/fleet/outbox/w19-apple-completion.md

Rerun VERIFY commands above. This delta depends on inherited session/audio/app
packages; it does not replace their ownership or acceptance reports.
