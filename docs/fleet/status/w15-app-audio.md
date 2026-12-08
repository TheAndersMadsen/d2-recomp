# w15-app-audio — terminal bounded delivery (2026-10-07)

STATUS: DONE for portable output/session integration; actual Apple/game audio
remains blocked on boot startup and guest-wide lifecycle coordination. Launch
gate unchanged. Complete w13-app-session and w12-audio status/outbox and original
wave10–13 missions read. Inherited dirty work preserved. No git writes, peer
edits, agents, installs, schedules/watchers, external messages, actual boot or
canonical builds. Aggregate acceptance belongs w15-build/root.

## READY TO COMMIT — exact wave15 delta

- platform/apple/apple_audio.c
- platform/apple/apple_audio.h
- platform/apple/apple_session.c
- platform/apple/apple_session.h
- platform/apple/checks/session_audio_test.c
- platform/apple/CMakeLists.txt
- docs/platform/apple.md
- docs/fleet/status/w15-app-audio.md
- docs/fleet/outbox/w15-app-audio.md

The session optionally attaches published DirectSound output hooks before guest
start. SDL wrappers call actual open_renderer/start/close functions with no
function-pointer casts. Main pumps the OR of all lifecycle pause reasons; stop
requests silence without joining. Successful guest join closes/joins output,
then detaches input. Natural completion follows the same path. Failed output
start joins callbacks; failed input attachment or pthread creation rolls back
output/input. Abandoned prestart output closes on destroy. Main owns output and
pause state; worker must retain adapter/arena until successful main join.

Dependencies: inherited w13 session/input/frame/lifecycle/CMake packages;
w12-audio dsound_adapters.c/header; published mixer.c/header and
platform/host/sdl_audio.c/header; existing portable runtime/SDL dependencies.
CMake adds d2rapple_audio and links it through d2rapple_session. Existing
app_main.c is unchanged in this wave: its pump/stop/join already consumes the
new optional behavior, but it never calls guest start or audio attachment.

## VERIFY — exact commands from repository root

```sh
sh build/w15-app-audio/run1/verify.sh
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
git diff --check -- platform/apple docs/platform/apple.md docs/fleet/status/w15-app-audio.md docs/fleet/outbox/w15-app-audio.md
python3 build/w15-app-audio/run1/verify_hashes.py
```

Executed verification output in build/w15-app-audio/run1/verify-final.log;
unique successful output directory: run1/verify-3Jr1cX. verify.sh creates fresh
unique output directories on every rerun, uses frozen work/ inputs, sequential
nice10 GCC then Clang C11 Wall/Wextra/Werror, CMake --parallel 1, Debug with
assertions, CTest timeout 30s (audio/session 15s). It separately runs the frozen
frame regression per compiler and both coordinator tests under Clang ASan/UBSan
with leak detection. No current-peer-source acceptance is inferred by rerunning
the frozen script. Actual output:

```text
[GCC]
100% tests passed, 0 tests failed out of 14
session: ownership, copy, coalescing, retry, pitch, resize, invalid upload, stop PASS
session: 2000 threaded frames coherent, main-thread callbacks, cooperative join PASS
[Clang]
100% tests passed, 0 tests failed out of 14
session: ownership, copy, coalescing, retry, pitch, resize, invalid upload, stop PASS
session: 2000 threaded frames coherent, main-thread callbacks, cooperative join PASS
[Clang ASan/UBSan, leak detection]
apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards)
apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)
apple source validation: PASS (58 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
[owned git diff --check: exit 0, no output]
```

The test uses real DirectSound COM calls and authored looping PCM to check
silence/resume across overlapping background/audio/import reasons. A synthetic
output thread verifies join on failed backend start and post-guest close;
stop's close sees silence. GNU linker wrapping injects pthread_create failure
on Linux. Real SDL wrappers open/start/close with the dummy driver; no physical
playback or callback-count/PCM claim is made for that final SDL smoke check.
Wrong-thread attachment, repeated join and premature destroy are also checked.

Initial private attempts failed honestly: first compile used nonexistent
thread teardown helper (corrected to published teardown APIs); next aggregate
was 13/14 because frozen tools/mpq.py was omitted from the fixture closure.
Added that Python dependency to the snapshot; final 14/14 above. Failure logs
remain gcc-build-first.log and pass2-gcc-test.log. No failing C was published.

## Hashes, drift and limits

Private evidence: build/w15-app-audio/run1/source-sha256.json (initial inputs),
tested-sha256.json (final tested source snapshot), published-sha256.json (seven
implementation/doc files), drift.json (peer drift), verify-final.log and
verify-3Jr1cX compiler/config/test logs. verify_hashes.py checks the six published
C/header/CMake files byte-for-byte against tested inputs and all seven files
against publication hashes; it reports current peer drift separately.

Two peer files changed since freeze: runtime/include/d2r/address_space.h and
runtime/src/address_space.c. Frozen earlier versions were compiled; latest
memory-owner implementation has not been validated by this package. Root must
accept/retest the combined dependency closure. No Apple SDK, Objective-C,
Metal, signing, device, game launch, gameplay, game sound, network or numerical
determinism evidence is claimed. Route replacement while running is not exposed.
Output hooks must honor stop/join; their final close can synchronously wait for
in-flight callbacks. Notification pause reaches audio on the next main pump,
not an immediate guest-wide fence. A failed open owns no stream but deliberately
retains the requested adapter pause state. Host exclusive ownership is required.

NEXT: w15-world uses the explicit pre-start init/output attach and post-join
DirectSound shutdown sequence in the outbox; real startup, target registration,
safe-point/save coordination and native Apple/device evidence remain separate.
