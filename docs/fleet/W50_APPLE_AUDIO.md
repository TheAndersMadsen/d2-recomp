# W50 Apple audio ownership

STATUS: done within assigned scope; ready for review. 2026-10-08.

Read docs/FLEET.md, docs/fleet/README.md, docs/fleet/FLEET_WAVE50.md,
W47_MEDIA_NEXT T3, W48_AUDIO_COMPOSE and actual composition/binding sources.
The brief's shortened fleet paths resolved under docs/fleet.
Inherited dirty changes were preserved. No git writes, nested agents, installs,
boot, aggregate, RE, private assets, or app_main changes.

## Ownership contract

Added explicit `d2r_apple_session_borrow_audio(session, retire, context)`.
The caller owns the initialized/registered binding, output hooks/context,
attachment, checked adapter retirement, and the arena. Apple borrows pause
admission; it calls neither binding close nor direct output close/shutdown in
borrowed mode. The owner-supplied retirement callback calls the real binding
try_close and maps 1/0/-1 to READY/PENDING/FAILED. This preserves binding
ownership without adding a binding link dependency to existing Apple targets.

Install before binding attachment so initial background pause is set before
output start. Existing open_audio explicitly selects legacy direct-output
ownership and is rejected after selecting borrowed mode. No default device
activation is added. Legacy callers and their rollback behavior are preserved.

After primary join, the existing completion fence establishes producer
quiescence; its READY is latched independently from audio retirement. Without
that fence the legacy run callback must join every producer. Retirement failure
or pending retains input, leaves the result untouched and refuses destruction.
Apple stops issuing pause changes as retirement begins. READY is latched;
subsequent joins do not call the retirement callback again. Destruction never
implicitly retries borrowed retirement. Unstarted/failed-start callers fence
external producers themselves and drive try_join; failed start forbids restart.
The callback is a trusted ownership contract, not proof against a lying owner.

W48 game_media_session already owns its binding and closes it from its
release_media hook after the runtime producer fence. Its Apple session remains
audio-unconfigured, exactly as its header requires. Do not install this new
retirement callback on a W48-owned session or replace its completion fence:
that would introduce two retirement drivers. The existing W48 path was read
only; this lane provides an explicit binding-owned alternative for Apple
session callers without changing that composition or its activation consumers.

## Focused verification

`python3 tests/astra_wave50/apple_audio_recipe.py` exited 0. Nine sequential
nice-10 C11 builds: GCC, Clang, Clang ASan/UBSan, each running existing legacy
session_audio_test, its new D2R_TEST_BINDING_AUDIO variant, and existing
session_test. All use -Wall -Wextra -Werror; all compile logs are empty.
The authored binding fixture uses actual Apple session, binding, adapter,
address space, dispatch and pthread modules, not copied lifecycle logic.
A link wrapper fails real DirectSound-region unmap twice before allowing retry.
The existing checks still build without binding-test definitions, preserving
current CMake linkage; the new recipe adds the binding only for verification.

The binding checks cover initial pause/resume, mixed-mode refusal, running
worker admission, pending producer fence, a callback-reported failure, two real
shutdown-pending retries, exact-once output close, refused destruction, retained
input/result, refused adapter reinit, eventual cleanup, no repeated fence or
retirement callback, and unstarted/failed-start cleanup. The existing legacy
fixture also retains threaded output join, pthread-create failure rollback,
failed output open/start, lifecycle pause OR, stop/natural exit and SDL dummy.

Frozen evidence: `build/w50-apple-audio/verify-_rg52t0u/` contains source copies,
inputs.json SHA-256 manifest, per-command JSON, compile/run logs, drift.json,
and outputs.json. Inherited owned/read-only input hashes are in
`build/w50-apple-audio/inherited-inputs.json`. No live input drift was observed;
read-only game_media_session and game_audio_binding c/h also retained their
initial hashes. SDL3 3.4.16 was already installed. No install was performed.

Actual output (each corresponding command and full log retained in that run):

```text
asan-ubsan-binding:
apple binding audio: PASS (producer fence, failed/pending retirement, exact-once close, refused destroy, unstarted/failed start)
apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)

asan-ubsan-coordination:
apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards, checkpoint owner isolation, completion poll/result, single join)

asan-ubsan-legacy:
apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)

clang-binding:
apple binding audio: PASS (producer fence, failed/pending retirement, exact-once close, refused destroy, unstarted/failed start)
apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)

clang-coordination:
apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards, checkpoint owner isolation, completion poll/result, single join)

clang-legacy:
apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)

gcc-binding:
apple binding audio: PASS (producer fence, failed/pending retirement, exact-once close, refused destroy, unstarted/failed start)
apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)

gcc-coordination:
apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards, checkpoint owner isolation, completion poll/result, single join)

gcc-legacy:
apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)

LIVE_DRIFT=[]
READONLY_OWNER_DRIFT=[]
```

`git diff --check -- platform/apple/apple_session.c platform/apple/apple_session.h platform/apple/checks/session_audio_test.c`
exited 0 with no output.

`python3 tools/repo_guard.py tree` exited 0:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

These are Linux authored lifecycle and SDL dummy checks, not Mac/iOS device,
real game, hardware audio, or gameplay acceptance. No W48 full composition rerun
or aggregate claim is made; existing W48 source hashes remained unchanged.

## Proposals and next step

No blocking changes outside ownership. Root/registration owner may register
`python3 tests/astra_wave50/apple_audio_recipe.py` as a focused target. No
app_main change is necessary in this lane. A future Apple activation owner must
choose the existing W48 composition or the explicit borrowed-session callback
contract, retain a single binding closer, and validate actual device behavior.

FILES:
- platform/apple/apple_session.c
- platform/apple/apple_session.h
- platform/apple/checks/session_audio_test.c
- tests/astra_wave50/apple_audio_recipe.py
- docs/fleet/W50_APPLE_AUDIO.md
- docs/fleet/status/w50-apple-audio.md
- docs/fleet/outbox/w50-apple-audio.md
