/* Opt-in, host-serialized audio/runtime composition. No guest entry wrapper. */
#ifndef D2R_GAME_MEDIA_SESSION_H
#define D2R_GAME_MEDIA_SESSION_H
#include "game_audio_binding.h"
#include "game_runtime_session.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_game_media_session d2r_game_media_session;
typedef struct d2r_game_media_session_config {
    d2r_memory *memory;
    d2r_pe_image *image;
    const d2r_game_launch_spec *launch;
    const d2r_video_backend *destination;
    uint32_t max_pixels;
    d2r_apple_lifecycle *lifecycle;
    d2r_apple_user32_input *input;
    d2r_game_audio_registration approval;
    /* NULL means no output. Otherwise explicit MIX output, copied on prepare;
     * user/stream dependencies remain borrowed until close joins callbacks.
     * No SDL subsystem reference or hardware backend is acquired implicitly. */
    const d2r_dsound_output_hooks *output;
    void *output_user;
    /* All mandatory, same completion/retry contract as runtime_session.
     * release_media handles OTHER media (gfx/cine), after audio retirement.
     * It must drop every gfx reference to the target union before READY.
     * release_resources runs after dispatch retirement; releases borrowed
     * CPU/TEB/image/arena/etc with checked results. It must tolerate startup
     * failure, including runtime prepare failure before audio initialization.
     * The composition frees its union only after this callback returns READY. */
    d2r_game_runtime_session_hooks hooks;
} d2r_game_media_session_config;

/* Owner must be the SDL/creator thread, with process/guest quiescence and no
 * unrelated DirectSound/dispatch owner. No producers may be admitted during
 * prepare. Runtime's competing lanes run first, then MIX init -> explicitly
 * approved dsound replacement -> optional attach, all before exposing session.
 * Caller still validates startup capability and primary CPU/TEB/group binding.
 *
 * Returns 1 ready; 0 failure. Requires *out == NULL. If *out stays NULL, caller
 * retains all cleanup responsibilities. A non-NULL *out on failure MUST be
 * retried with abort_unstarted until complete; do not enter guest or free arena.
 * Registration may have partially changed imports; teardown retires dispatch.
 *
 * Owns binding, sorted target union, runtime and newly created Apple session.
 * Borrows memory/image, contract strings, lifecycle/input/destination context,
 * and callback contexts until successful cleanup. launch itself is only read
 * during prepare (runtime copies its usual configuration). Resources are never
 * unconditionally freed: release_resources is the caller's checked owner.
 * Do not mix direct audio lifecycle/Apple open_audio with this composition.
 * Its Apple session has NO audio ownership or automatic audio pause policy.
 * Host must explicitly implement pause policy if required. No recursive calls
 * from hooks, cancellation/longjmp, or external runtime lifecycle operations. */
int d2r_game_media_session_prepare(d2r_game_media_session **out,
    const d2r_game_media_session_config *config, char *error, size_t error_size);
/* Borrow only after successful prepare; remains available during pending poll
 * for input pumping/stop. Existing Apple start/pump/stop APIs are allowed;
 * open_audio and completion-fence replacement are forbidden.
 * A failed start must be followed by abort_unstarted (not a new prepare). */
d2r_apple_session *d2r_game_media_session_borrow(d2r_game_media_session *owner);
/* Runtime/union view for startup CPU binding and gfx installation. Never retire
 * externally. Use this runtime's spec->targets/count for gfx, not original base.
 * View is invalid once teardown begins; cache no references past media release. */
const d2r_game_launch_spec *d2r_game_media_session_spec(d2r_game_media_session *owner);
/* Same return convention as runtime_session: 1 complete, 0 pending, -2 retryable
 * failure, -1 misuse. After poll begins borrow remains available for input pump/
 * stop, but no new start is allowed. abort_unstarted withdraws the borrowed view.
 * Successful producer fence/output close/media/resource steps run only once. */
int d2r_game_media_session_poll(d2r_game_media_session *owner,
    int *worker_result, char *error, size_t error_size);
int d2r_game_media_session_abort_unstarted(d2r_game_media_session *owner,
    char *error, size_t error_size);
/* Refuses incomplete teardown. NULL handle is idempotent. */
int d2r_game_media_session_destroy(d2r_game_media_session **owner);
#ifdef __cplusplus
}
#endif
#endif
