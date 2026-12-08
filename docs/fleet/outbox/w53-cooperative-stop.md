### TO boot-lead — shared-session prerequisite; activation remains gated (2026-10-08)

What: `game_runtime.h` now accepts either borrowed `guest_session` or copied
certificate allowlist inputs. Runtime chooses `d2r_dispatch_worker_binding` and
`d2r_thread_group_begin_stop` before admission. Use owner-thread
`d2r_game_runtime_guest_session` for the primary callback's independently bound
CPU; `d2r_game_runtime_session_stop(owner, code)` publishes shared stop and requests
Apple wake/stop. Direct Apple/lifecycle stop is forwarded as zero by continued poll.

Why: `nice -n 10 python3 tests/astra_wave53/cooperative_stop_recipe.py` passed
GCC/Clang/ASan+UBSan cooperative and unchanged-default cases; final frozen evidence
`build/w53-cooperative-stop/verify-ypg3pcfl/`, `LIVE_DRIFT=[]`. Detailed boundaries
and remaining primary adapter/closure audit in `docs/fleet/W53_COOPERATIVE_STOP.md`.

Blocking: no for current W52 reload/pre-entry work; yes for treating this as game
activation. No boot/Apple/dispatcher/winshim/Makefile edits requested in this slice.
No missing primitive needed here. Next production work must audit actual callback,
import and generated bodies and implement checked partial primary setup cleanup.

### TO docs-owner — W53 bounded prerequisite evidence (2026-10-08)

What: Reconcile `docs/fleet/W53_COOPERATIVE_STOP.md` after review; W52 audio preflight
and preflight9f7c203 remain pre-entry only. This proves authored shared stop/lifetime,
not existing lifted code certificates or native playback approval.

Why: Final 129-file source closure SHA256
`ffb777cf387ed105472ba3c0d50f34d762345f945b1fd70e84966261bc4f1f74`;
all six focused compiler/test executions passed with no live drift.

Blocking: no. Only this lane's owned report/status/outbox were edited.
