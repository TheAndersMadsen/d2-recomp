/* Portable Apple session coordinator. No runtime initializer or guest entry. */
#ifndef D2R_APPLE_SESSION_H
#define D2R_APPLE_SESSION_H
#include "game_session.h"
#include "d2r/dsound_adapters.h"
#include "apple_lifecycle.h"
#include "apple_user32_input.h"

/* C++ linkage contract: these declarations bind unmangled against the C
 * implementation (apple_session.c). Included headers keep their own
 * contracts; this guard covers only the declarations below. */
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_apple_session d2r_apple_session;
typedef int (*d2r_apple_session_run)(d2r_apple_session *, void *);
/* Creator must be SDL main. Borrows lifecycle/input and destination context;
 * they outlive destroy. Input must be initialized and unattached. */
d2r_apple_session *d2r_apple_session_create(const d2r_video_backend *destination,
    uint32_t max_pixels, d2r_apple_lifecycle *lifecycle,
    d2r_apple_user32_input *input);
/* Explicit opt-in: callback executes on the creator/SDL main thread, only
 * after primary pthread join and before output close or input detach. Install
 * before start (NULL restores legacy behavior). 1 installed, 0 rejected.
 * The callback must actually close admission/join children and fence other
 * producers, retaining runtime adapters, binding, arena and callback contexts.
 * READY is a caller assertion, not independent proof of runtime quiescence.
 * PENDING/FAILED retain everything and invoke the callback again on next join.
 * READY is latched; cleanup and callback are not repeated after success.
 * Do not recursively join/poll/destroy (rejected), or release borrowed owners.
 * Callback/context outlive successful join; callbacks must return normally.
 * A failed/unattempted start has no worker, so rollback skips this fence. */
typedef enum d2r_apple_completion_status {
    D2R_APPLE_COMPLETION_FAILED = -2,
    D2R_APPLE_COMPLETION_PENDING = 0,
    D2R_APPLE_COMPLETION_READY = 1
} d2r_apple_completion_status;
typedef d2r_apple_completion_status (*d2r_apple_session_completion_fence)(
    d2r_apple_session *, void *);
int d2r_apple_session_set_completion_fence(d2r_apple_session *s,
    d2r_apple_session_completion_fence fence, void *user);
/* Binding-owned mode: main only, once before start and BEFORE the binding
 * attaches output. Binding is initialized/registered by the caller. Apple
 * borrows pause admission only; it never opens/closes output or shuts down the
 * adapter in this mode. borrow_audio sets initial pause before output start.
 * The owner callback must drive checked binding retirement (try_close), mapping
 * 1/0/-1 to READY/PENDING/FAILED. Called on main after primary join and the
 * completion fence; without a fence run must join every producer itself.
 * READY asserts output callbacks joined AND adapter allocations retired.
 * Pending/failure retains input/result and refuses destroy; try_join retries.
 * READY is latched. No pause calls after retirement begins, even on pump/stop.
 * Callback/context and arena remain alive until READY. Do not recursively
 * mutate/start/join/destroy this session from the callback.
 * Failed/unattempted start: caller fences all external producers, then calls
 * try_join to retire; destroy alone refuses without invoking the callback.
 * Failed start closes admission to restart. No mode switching, including after
 * retirement; open_audio is rejected. Returns 1 installed, 0 refused.
 * W48 game_media_session already drives binding retirement in release_media:
 * leave its Apple session audio-unconfigured; do not install a second closer
 * with this API or replace its completion fence. */
int d2r_apple_session_borrow_audio(d2r_apple_session *s,
    d2r_apple_session_completion_fence retire, void *user);
/* Legacy direct-output mode (incompatible with binding-owned audio).
 * Main only, before start; 1 success, 0 failure. Optional single-process output.
 * Boot initializes DirectSound MIX and host audio first, exclusively handing
 * output lifecycle and pause control to this session until join/destroy.
 * Hooks/user and adapter/arena/audio subsystem outlive successful join. No
 * external output open/close/init/shutdown while attached. Worker must leave
 * DirectSound initialized: main closes/joins output after guest join, then boot
 * may shutdown DirectSound and quit audio. Failed output open is retryable.
 * Once attached, a failed start rolls back output as well as input. */
int d2r_apple_session_open_audio(d2r_apple_session *s,
    const d2r_dsound_output_hooks *hooks, void *user);
/* Main only, one shot. Boot prepares borrowed USER32 host BEFORE start. Callback
 * in legacy mode owns runtime init/run/cleanup except attached DirectSound
 * lifetime and joins all guest children before returning. With a completion
 * fence, the creator owns runtime prepare/quiesce/retire/destroy on that same
 * thread; run owns primary execution only and retains all dependencies for
 * the fence and subsequent main-thread media cleanup. Runtime retire must
 * follow output/binding/gfx/cine cleanup, never occur inside the fence.
 * Keep borrowed host alive until successful join (main detaches it there).
 * Failed start rolls back attachment. Does not install global runtime backends. */
int d2r_apple_session_start(d2r_apple_session *s, d2r_u32_host *host,
    d2r_apple_session_run run, void *user);
/* Worker only: install this CPU capture backend into serialized GDI/D2Gfx.
 * Detach upstream pointers before run returns. Never call SDL from run. */
d2r_video_backend *d2r_apple_session_capture_backend(d2r_apple_session *s);
void d2r_apple_session_set_destination_indexed8(d2r_apple_session *s,
    d2r_video_upload_indexed8_fn fn);
d2r_video_upload_indexed8_fn d2r_apple_session_capture_indexed8(d2r_apple_session *s);
/* Only the active run callback may checkpoint this session. Main, unrelated
 * threads (including guest children), and callbacks for other sessions return 0
 * without saving or parking. 0 also means stop; 1 means allowed to continue.
 * Outside runtime locks. Before calling, boot must drain admitted
 * input releases and coordinate every guest child at a safe boundary. This gate
 * alone does not establish that barrier or serialize live character saves. */
int d2r_apple_session_checkpoint(d2r_apple_session *s);
int d2r_apple_session_stopping(d2r_apple_session *s);
/* Main only. Always services input, even with present=0 while backgrounded.
 * Returns game_session_pump result; present=0 returns 0. */
int d2r_apple_session_pump(d2r_apple_session *s, int present);
/* Main only, nonblocking: cancel input, stop publication AND wake pause gate.
 * Keep pumping input and polling join; do not destroy runtime/renderer early. */
int d2r_apple_session_stop(d2r_apple_session *s);
/* Main only: 0 primary busy/fence pending, 1 joined/not started,
 * -1 wrong thread/argument/reentrant, -2 fence failed (retryable).
 * Only 1 writes result, completes audio retirement and detaches borrowed input. A
 * primary join alone does not permit releasing dependencies in fenced mode.
 * Runtime owner may destroy the host only after successful completion. */
int d2r_apple_session_try_join(d2r_apple_session *s, int *result);
/* Main only: 0 unstarted/running/pending, 1 completed and joined,
 * -1 usage/join error, -2 retryable fence failure.
 * Poll on every main iteration, including background. On 1, writes the run
 * callback result if non-NULL; otherwise leaves *result unchanged. Repeated
 * polls return the same result without joining/closing/detaching again.
 * Uses try_join's audio/input cleanup; audio close may wait for callbacks.
 * Completion does not request lifecycle stop or destroy borrowed resources. */
int d2r_apple_session_poll_completion(d2r_apple_session *s, int *result);
/* Main only: set or clear external audio interruption pause without pausing the
 * cooperative lifecycle or blocking background network/game threads. */
void d2r_apple_session_set_audio_interrupted(d2r_apple_session *s, int interrupted);
/* Main only; refuses an unjoined worker, unresolved completion fence, or
 * borrowed audio awaiting checked retirement.
 * Does not invoke/retry the fence; call try_join/poll_completion first.
 * NULL is success. */
int d2r_apple_session_destroy(d2r_apple_session *s);

#ifdef __cplusplus
}
#endif
#endif
