/* Opt-in owner-thread teardown composition; no guest startup API. */
#ifndef D2R_GAME_RUNTIME_SESSION_H
#define D2R_GAME_RUNTIME_SESSION_H
#include "game_runtime.h"
#include "apple_session.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_game_runtime_session d2r_game_runtime_session;
typedef d2r_apple_completion_status (*d2r_game_runtime_session_step)(void *);
typedef struct d2r_game_runtime_session_hooks {
    /* REQUIRED: actually fence/join every non-group producer (cine/native/input)
     * that can touch runtime/media. READY must prevent future admission too.
     * Runs after the real runtime child barrier, before session output close.
     * Must tolerate main-thread input pumping while completion is pending. */
    d2r_game_runtime_session_step fence_producers;
    /* REQUIRED: after output close/input detach, close binding and detach/
     * uninstall gfx/cine with runtime tables/arena still live. */
    d2r_game_runtime_session_step release_media;
    /* REQUIRED: after session destruction and runtime retirement, release union,
     * CPU/TEB, image, arena and remaining borrowed resources with checked results.
     * READY means all caller resource release succeeded. */
    d2r_game_runtime_session_step release_resources;
    void *user;
} d2r_game_runtime_session_hooks;

/* Transfer BOTH handles only on success (clear caller pointers). Requires a
 * PREPARED runtime and an unstarted session on their SAME creator/prepare thread.
 * All callbacks are mandatory, copied, and run on that thread. No entry or stop
 * capability is certified. Caller still owns startup capability validation and
 * primary CPU/TEB/group binding using existing APIs; no start wrapper is offered.
 * Hook PENDING/FAILED retains the current stage; hooks must resume any partial
 * cleanup themselves. READY is irrevocable and each successful hook is latched.
 * Borrowed dependencies/hooks survive completion. No external runtime lifecycle,
 * session fence replacement/join/destroy or new guest admission after teardown.
 * Session lifecycle/input/destination contexts outlive session destruction.
 * Do not longjmp/cancel or recursively drive teardown from callbacks. */
d2r_game_runtime_session *d2r_game_runtime_session_adopt(
    d2r_game_runtime **runtime, d2r_apple_session **session,
    const d2r_game_runtime_session_hooks *hooks);
/* Owner-thread borrowed session for existing start/pump/stop APIs. NULL after
 * session destruction. Stop merely requests stop; keep pumping while pending. */
d2r_apple_session *d2r_game_runtime_session_borrow(d2r_game_runtime_session *owner);
/* Owner-thread stop bridge: publish to the optional shared guest session and
 * request Apple stop/wake. First guest code wins; legacy keeps Apple-only stop.
 * Returns 1 accepted, 0 invalid/reentrant/teardown-completed owner. Continue
 * pump/poll: blocked/suspended children still need their documented policy. */
int d2r_game_runtime_session_stop(d2r_game_runtime_session *owner, uint32_t code);
/* Started session only: primary join -> child quiesce -> producer fence ->
 * session output close/input detach -> media release -> session destruction ->
 * runtime retire -> resource release -> runtime destroy. Returns 1 complete,
 * 0 pending/BUSY, -2 retryable failure, -1 usage/native-join error. Only 1 writes worker_result.
 * Before polling, an Apple/lifecycle stop is forwarded to the optional shared
 * guest session with code zero (first code wins). Direct Apple stop therefore
 * requires continued owner polling; stop above publishes immediately.
 * Each successful stage is latched; failed stages retain owners and retry.
 * A child barrier may wait for native TLS cleanup: never hold required locks.
 * Unstarted sessions remain pending; use abort_unstarted for startup rollback. */
int d2r_game_runtime_session_poll(d2r_game_runtime_session *owner,
    int *worker_result, char *error, size_t error_size);
/* Proves no successful start through the real session pre-start setter before
 * fencing. Handles failed/unattempted startup; rejects a started session.
 * No producers may have been admitted by a failed start's caller. Session's own
 * failed-start output rollback cannot be retroactively fenced by this adapter.
 * Once accepted, startup is forbidden and retries use this function. */
int d2r_game_runtime_session_abort_unstarted(d2r_game_runtime_session *owner,
    char *error, size_t error_size);
/* Only after complete teardown, on owner thread. NULL handle is idempotent. */
int d2r_game_runtime_session_destroy(d2r_game_runtime_session **owner);
#ifdef __cplusplus
}
#endif
#endif
