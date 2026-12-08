# w45-audio-cleanup-repair

STATUS: DONE — owned implementation and focused verification; ready for independent review.

FILES:
- runtime/src/dsound_adapters.c
- runtime/include/d2r/dsound_adapters.h
- platform/host/game_audio_binding.c
- platform/host/game_audio_binding.h
- tests/astra_wave45/audio_cleanup_retry_test.c
- docs/fleet/W45_AUDIO_CLEANUP.md
- docs/fleet/status/w45-audio-cleanup-repair.md
- docs/fleet/outbox/w45-audio-cleanup-repair.md
- ignored build/w45-audio-cleanup-repair/ evidence and runners

VERIFY:
`python3 build/w45-audio-cleanup-repair/verify.py` exit 0:
GCC, Clang and ASan/UBSan each passed the real composition retry, device/object/PCM
failure matrix, creation rollback, threaded output open/start/close paths, legacy
retry and same-arena reinit. Exact output and portable recipe in W45_AUDIO_CLEANUP.md.
Final freeze: freeze-v8gqpz50. LIVE_DRIFT=[]; frozen inputs and outputs hashed.
`python3 build/w45-audio-cleanup-repair/compat.py` exit 0:
```
audio adapters: PASS (13012 checks, 0 failures)
game audio binding: PASS merge, explicit cached import precedence, SDL failure/retry, PCM, close/reopen, two arena cycles (196 checks)
```
Final compatibility run: compat-1zlu05vd.
`python3 tools/repo_guard.py tree` exit 0:
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
`git diff --check` exit 0, no output.

STATUS DETAILS: Checked shutdown/close retain allocation ledger, arena and binding
until successful cleanup. Legacy wrappers retain retry authority. No success while
pending object/PCM/fixed-page releases remain. Output joins once; final PCM callback
contract preserved. Native fixture evidence only: no in-game audio claim, hardware
acceptance or running-child stop claim. No global aggregate or game boot was run.
Inherited edits preserved. Intermediate validation failures and corrections are
recorded in the report; final listed runs passed.

PROPOSALS: Historical runtime_integration_test.c still intentionally asserts the old
GAP and is expected to fail against repaired production. Its owner should convert
it after independent review, preserve the dated review, cross-link the repair, and
register the new regression in the owning build recipe. Callers needing retirement
proof must use checked close and retain arenas on 0/-1. No coordinator change needed.

NEXT: Independent review, then owner-authorized historical fixture/recipe updates.
