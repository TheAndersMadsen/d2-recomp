/* CPU frame handoff and cooperative worker lifetime; no game/PE initializer. */
#ifndef D2R_GAME_SESSION_H
#define D2R_GAME_SESSION_H
#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_game_session d2r_game_session;
typedef int (*d2r_game_session_run)(d2r_game_session *, void *);

/* Call on the SDL main thread. Copies the destination vtable; its ctx must
 * outlive this session. Renderer creation/destruction remain the shell's job.
 * max_pixels bounds each CPU surface/frame; 0 is invalid. Two capture surfaces
 * permit create-new-before-destroy-old resolution changes. */
d2r_game_session *d2r_game_session_create(const d2r_video_backend *destination,
                                          uint32_t max_pixels);
/* Main thread, before start: attach optional Mode B 8-bit indexed upload
 * function for `destination`. capture_indexed8() returns non-NULL iff set. */
void d2r_game_session_set_destination_indexed8(d2r_game_session *s,
                                               d2r_video_upload_indexed8_fn fn);
d2r_video_upload_indexed8_fn d2r_game_session_capture_indexed8(d2r_game_session *s);
/* CPU-only Mode A backend: install in a guest-thread GDI bridge or D2Gfx driver.
 * Exactly one serialized producer may use it. upload copies shadow32 immediately;
 * present publishes pixels+palette as one immutable frame. Guest writers must
 * not mutate the source during upload (or during upstream GDI/LUT capture).
 * No SDL calls occur here. Palette-only changes need a new present. Invalid
 * uploads poison that surface's next present; a full valid upload recovers it.
 * Unconsumed frames are replaced by the newest complete frame. */
d2r_video_backend *d2r_game_session_capture_backend(d2r_game_session *s);
/* Creator/main thread only: 1 submitted, 0 idle, -1 wrong thread/arguments,
 * -2 destination create failed (frame retained for retry). Backend void hooks
 * cannot report actual GPU upload/present errors. No lock held during hooks.
 * Not reentrant; backend callbacks must not destroy/pump the session. */
int d2r_game_session_pump(d2r_game_session *s);
/* Optional one-shot worker. run initializes/runs/cleans up caller-owned runtime.
 * It must poll stopping at safe boundaries outside runtime locks and must join
 * its own guest children before returning. Do not use capture from another
 * thread once started. start and try_join are creator/main-thread only.
 * try_join: 0 still running; 1 joined (or never started); -1 wrong thread/error.
 * A completed worker may leave one final frame available to pump. */
int d2r_game_session_start(d2r_game_session *s, d2r_game_session_run run, void *user);
int d2r_game_session_try_join(d2r_game_session *s, int *result);
/* Any thread. stop briefly locks frame publication, but never waits for worker
 * exit. It rejects future frame publications; it does
 * not cancel threads, wake caller-owned pause gates, or discard queued frames.
 * Shell must separately wake its lifecycle gate when stopping. */
void d2r_game_session_request_stop(d2r_game_session *s);
int d2r_game_session_stopping(d2r_game_session *s);
/* Main thread, after successful try_join AND external producers are quiescent.
 * Returns 0 if worker still joinable or wrong thread; 1 freed (also for NULL).
 * Caller must detach upstream backend pointers before destroying. */
int d2r_game_session_destroy(d2r_game_session *s);
#ifdef __cplusplus
}
#endif
#endif
