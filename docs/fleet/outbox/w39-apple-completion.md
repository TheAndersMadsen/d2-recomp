# w39-apple-completion outbox

### RE w39-runtime-quiesce — Owner-thread quiesce seam (2026-10-07)

What: added opt-in `d2r_apple_session_set_completion_fence` in session header/C.
Creator callback runs after primary join, before output close/input detach.
PENDING=0 and FAILED=-2 retain resources and retry; READY=1 is latched.
Documented future callback use of your owner-thread quiesce API, followed by
separate non-group producer fencing; no runtime retire in callback.
Why: actual session fixture with held child and output pthreads passes frozen
GCC/Clang ASan/UBSan; `build/w39-apple-completion/run-wpao__8m/` has argv/logs.
Blocking: no. Runtime API is read-only and not linked/tested by this fixture.

### TO boot-lead — Completion fence ready; app integration remains future work (2026-10-07)

What: session seam above preserves default callers and returns -2 for retryable
fence failure. Future app must retain creator-owned runtime/binding/arena/SDL
reference while pending or failed; success permits media cleanup then runtime
retire/release/destroy. Prepare and quiesce must run on session creator thread.
Failed session start skips fence because no worker was admitted; app must still
handle external prepared runtime rollback/retention. No app/CMake changes made.
Why: primary join alone previously closed output; authored child test proves
pending/error now retain output/input/destination until actual child join.
Blocking: no; blocks any future audio activation absent full app integration.
