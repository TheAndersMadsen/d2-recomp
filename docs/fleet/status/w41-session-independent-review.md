# w41-session-independent-review

STATUS: done — scoped independent review of frozen pre-worker-binding composition.
No implementation defect found. Production read-only; root alone commits.

READY TO COMMIT:
- tests/astra_wave41/runtime_session_review_test.c
- docs/fleet/RUNTIME_SESSION_REVIEW.md
- docs/fleet/status/w41-session-independent-review.md
- docs/fleet/outbox/w41-session-independent-review.md

VERIFY (actually run):
`nice -n 10 python3 -B build/w41-session-independent-review/verify.py`
GCC and Clang compile exit 0; both ASan/UBSan test exits 0:
```
PASS adoption: missing hooks/allocation/foreign session/started/phase; handles and prior fence retained
PASS partial media mode 0: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS partial media mode 1: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS independent runtime/session review (authored host lifetimes only)
Source drift: ['runtime/include/d2r/winshim.h', 'runtime/src/winshim.c']
```
`python3 -B tools/repo_guard.py tree`
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Evidence: build/w41-session-independent-review/run-9wdwsxwi/.
All shared frozen input hashes match root run-scpflben (recorded drift []),
including dispatcher racefix. Current worker-stop-binding is excluded. The helper
now writes unique replay directories from that preserved production closure.
For exact saved-argv replay, see RUNTIME_SESSION_REVIEW.md; root should re-run
that command or the helper, and the guard. For current integration, freeze fresh
production, replace the wave40 fixture in its recipe with this fixture, and link
--wrap=calloc and --wrap=pthread_create only.

PROPOSALS: no production fix. Keep native-producer admission and failed-start
preconditions explicit; independently verify final winshim integration.
NEXT: root reviews these four files and tests the completed worker-binding closure.
No gameplay, real audio output, device, gfx/cine cleanup or fake activation claim.

Final handoff drift update: `runtime/include/d2r/video_driver.h` also changed.
The two-file drift assertion exited 1 on that newly detected edit. `diff -u`
confirmed it is comment-only pixel-contract correction; final recorded drift is
video_driver.h, winshim.h, winshim.c. No review-test or session-source drift.
