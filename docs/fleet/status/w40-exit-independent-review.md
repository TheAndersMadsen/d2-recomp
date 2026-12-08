# w40-exit-independent-review

STATUS: done — independent review, one open P2 inherited resolver race.
Production read-only; no gameplay/shutdown acceptance. No additional defect
found in sticky publication, nested cleanup, resolver stop branch, capability
admission, or generated guards. See `../EXIT_INDEPENDENT_REVIEW.md`.

READY TO COMMIT: review report and diagnostic fixture are complete. Root alone
commits. The diagnostic TSan run intentionally fails on the unfixed production
race; normal success proves the contention path only, not race freedom.

Exact owned files:

- tests/astra_wave40/test_exit_independent.py
- docs/fleet/EXIT_INDEPENDENT_REVIEW.md
- docs/fleet/status/w40-exit-independent-review.md
- docs/fleet/outbox/w40-exit-independent-review.md

VERIFY (commands actually executed; root can rerun):

- `python3 tests/astra_wave40/test_exit_independent.py`: exit 0; GCC and Clang
  each `PATH CONFIRMED: two cold misses; one enters slow path after publication; 400000 warm reads`.
  Final `build/w40-exit-independent-review/frozen-7o6qe0a8`.
- `python3 tests/astra_wave40/test_exit_independent.py --tsan > build/w40-exit-independent-review/tsan-final.log 2>&1`:
  exit 1, underlying GCC probe 66; `SUMMARY: ThreadSanitizer: data race runtime/src/dispatch.c:283 in bind_thunk`;
  `ThreadSanitizer: reported 1 warnings`. Final `build/w40-exit-independent-review/frozen-_r26fw5l`.
- Both final runs: `FROZEN_HASH_CHECK PASS []`, `LIVE_DRIFT []`.
- `python3 tools/repo_guard.py tree`: exit 0;
  `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

PROPOSALS: root assign under-lock cache recheck; own outbox has evidence.
NEXT: owner fixes inherited cache race, reruns TSan contention fixture, then
root integrates alongside separately owned USER32/CRT work. No aggregate gate
registration is requested for an intentionally failing diagnostic.
