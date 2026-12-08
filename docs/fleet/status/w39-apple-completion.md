# w39-apple-completion status

2026-10-07 — DONE for owned portable session seam. READY TO COMMIT.
Root alone commits. Inherited untracked session files preserved and extended.
No installs, git writes, nested agents, app launch, Apple execution, aggregate,
realgame translation or edits outside ownership.

FILES (complete):

- platform/apple/apple_session.c
- platform/apple/apple_session.h
- tests/astra_wave39/apple_completion_fence_test.c
- docs/fleet/APPLE_COMPLETION_FENCE.md
- docs/fleet/status/w39-apple-completion.md
- docs/fleet/outbox/w39-apple-completion.md

Opt-in creator callback after primary native join, before output close and input
detach. PENDING/FAILED retain output/input/destination and retry. READY latched;
output/input cleanup once. Result only published on success. Wrong-thread and
recursive join/destroy rejected. Default, stop, startup rollback retained.
The callback's READY is an owner assertion, not independently proven quiescence.

VERIFY (exact root commands to rerun):

```sh
nice -n 10 python3 -B build/w39-apple-completion/verify.py
nice -n 10 python3 -B build/w39-apple-completion/verify_legacy.py
python3 tools/repo_guard.py tree
```

Ignored helpers retain frozen sources, hashes, compile argv, versions and logs;
one nice10 compiler at a time, GCC then Clang, ASan/UBSan, C11 Wall/Wextra/Werror.
Final new fixture: `build/w39-apple-completion/run-wpao__8m/`.
Both: compile exit 0, positive exit 0, actual output:

```text
PASS unstarted: clear fence, invalid start rollback, destroy without callback
PASS mode 0: primary join once, fence calls 0, output closes 1, arena last
PASS mode 1: primary join once, fence calls 7, output closes 1, arena last
PASS mode 2: primary join once, fence calls 7, output closes 1, arena last
PASS mode 3: primary join once, fence calls 7, output closes 2, arena last
PASS apple completion fence: legacy/natural/cancel/start-retry; pending/error retention; owner/reentry; real child and output joins
Source drift: []
```

Legacy closure: `build/w39-apple-completion/run-agvz4ijo/`.
Both: compile exit 0, positive exit 0, expected skip-close exit 1:

```text
audio async: stop PASS held callback, guest join, close once, arena last
audio async: natural PASS held callback, guest join, close once, arena last
audio async lifecycle: PASS SDL dummy / real COM PCM / session teardown
FAIL line 125: atomic_load(&p->active) == 0
Source drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

STATUS: tested frozen closures green only. New test uses actual session and
DSOUND with authored native child/output threads; legacy test uses SDL dummy.
Neither proves runtime-group integration or Apple/device/game audio.

PROPOSALS: root assign future app_main/CMake integration for creator-owned runtime
prepare/quiesce, separate non-group callback fences, retained binding/arena/union/
SDL ref, output then media cleanup, runtime retire, checked release and destroy.
No activation automatically follows this change. Consider registering this fixture
under its build owner with pthread_create/pthread_join linker wrappers.

NEXT: compose runtime quiesce with the app resource owner in a separately owned,
authorized future closure. See APPLE_COMPLETION_FENCE.md and own outbox.
