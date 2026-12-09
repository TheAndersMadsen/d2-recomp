#include "apple_session.h"
#include <pthread.h>
#include <stdlib.h>

struct d2r_apple_session {
    pthread_t owner;
    d2r_game_session *frames;
    d2r_apple_lifecycle *lifecycle;
    d2r_apple_user32_input *input;
    d2r_apple_session_run run;
    void *user;
    int attached, audio, audio_interrupted, completing, fence_done;
    int borrowed_audio, audio_retiring, audio_done;
    d2r_apple_session_completion_fence retire_audio;
    void *audio_user;
    d2r_apple_session_completion_fence fence;
    void *fence_user;
};
/* Identity is local to the executing callback, not a reusable pthread ID.
 * Guest child threads must use the boot-owned coordination protocol. */
static _Thread_local d2r_apple_session *worker_session;

static int owner(d2r_apple_session *s) {
    return s && pthread_equal(s->owner, pthread_self());
}
d2r_apple_session *d2r_apple_session_create(const d2r_video_backend *destination,
    uint32_t max_pixels, d2r_apple_lifecycle *lifecycle,
    d2r_apple_user32_input *input) {
    if (!lifecycle || !input || !input->controls || input->host) return NULL;
    d2r_apple_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->frames = d2r_game_session_create(destination, max_pixels);
    if (!s->frames) { free(s); return NULL; }
    s->owner = pthread_self(); s->lifecycle = lifecycle; s->input = input;
    return s;
}
int d2r_apple_session_set_completion_fence(d2r_apple_session *s,
    d2r_apple_session_completion_fence fence, void *user) {
    if (!owner(s) || s->run || s->completing) return 0;
    s->fence = fence; s->fence_user = user;
    return 1;
}
static int run_worker(d2r_game_session *frames, void *user) {
    d2r_apple_session *s = user;
    (void)frames;
    worker_session = s;
    int result = s->run(s, s->user);
    worker_session = NULL;
    return result;
}
static void audio_pause(d2r_apple_session *s) {
    if (s->audio_retiring || s->audio_done) return;
    d2r_apple_lifecycle_status status;
    d2r_apple_lifecycle_snapshot(s->lifecycle, &status);
    d2r_dsound_set_paused(s->audio_interrupted || status.reasons != 0 ||
        status.stopping || d2r_game_session_stopping(s->frames));
}
static void audio_close(d2r_apple_session *s) {
    if (!s->audio) return;
    d2r_dsound_output_close(); /* hook must join callbacks before returning */
    s->audio = 0;
}
int d2r_apple_session_borrow_audio(d2r_apple_session *s,
    d2r_apple_session_completion_fence retire, void *user) {
    if (!owner(s) || s->run || s->completing || s->audio ||
        s->borrowed_audio || !retire || d2r_apple_session_stopping(s)) return 0;
    s->borrowed_audio = 1; s->retire_audio = retire; s->audio_user = user;
    audio_pause(s);
    return 1;
}
int d2r_apple_session_open_audio(d2r_apple_session *s,
    const d2r_dsound_output_hooks *hooks, void *user) {
    if (!owner(s) || s->run || s->completing || s->audio ||
        s->borrowed_audio || d2r_apple_session_stopping(s) ||
        !hooks || !hooks->open || !hooks->start || !hooks->close) return 0;
    /* Exclusive adapter ownership is required even on failure. Set pause before
     * start can invoke a callback; never briefly advance a background session. */
    audio_pause(s);
    if (d2r_dsound_output_open(hooks, user)) return 0;
    s->audio = 1;
    return 1;
}
int d2r_apple_session_start(d2r_apple_session *s, d2r_u32_host *host,
    d2r_apple_session_run run, void *user) {
    if (!owner(s) || s->run || s->completing || s->audio_retiring) return 0;
    if (!run || d2r_apple_session_stopping(s) ||
        !d2r_apple_user32_input_attach(s->input, host)) {
        audio_close(s);
        if (s->borrowed_audio) s->audio_retiring = 1;
        return 0;
    }
    if (s->audio || s->borrowed_audio) audio_pause(s);
    s->run = run; s->user = user;
    if (!d2r_game_session_start(s->frames, run_worker, s)) {
        s->input->host = NULL; s->run = NULL; s->user = NULL;
        audio_close(s);
        if (s->borrowed_audio) s->audio_retiring = 1;
        return 0;
    }
    s->attached = 1;
    return 1;
}
d2r_video_backend *d2r_apple_session_capture_backend(d2r_apple_session *s) {
    return s ? d2r_game_session_capture_backend(s->frames) : NULL;
}
void d2r_apple_session_set_destination_indexed8(d2r_apple_session *s,
    d2r_video_upload_indexed8_fn fn) {
    if (s) d2r_game_session_set_destination_indexed8(s->frames, fn);
}
d2r_video_upload_indexed8_fn d2r_apple_session_capture_indexed8(d2r_apple_session *s) {
    return s ? d2r_game_session_capture_indexed8(s->frames) : NULL;
}
int d2r_apple_session_stopping(d2r_apple_session *s) {
    if (!s || d2r_game_session_stopping(s->frames)) return 1;
    d2r_apple_lifecycle_status status;
    d2r_apple_lifecycle_snapshot(s->lifecycle, &status);
    return status.stopping;
}
int d2r_apple_session_checkpoint(d2r_apple_session *s) {
    return s && worker_session == s && !d2r_apple_session_stopping(s) &&
        d2r_apple_lifecycle_checkpoint(s->lifecycle) &&
        !d2r_apple_session_stopping(s);
}
int d2r_apple_session_pump(d2r_apple_session *s, int present) {
    if (!owner(s)) return -1;
    if (s->audio || s->borrowed_audio) audio_pause(s);
    d2r_apple_user32_input_service(s->input);
    return present ? d2r_game_session_pump(s->frames) : 0;
}
int d2r_apple_session_stop(d2r_apple_session *s) {
    if (!owner(s)) return 0;
    d2r_apple_user32_input_cancel(s->input);
    d2r_game_session_request_stop(s->frames);
    d2r_apple_lifecycle_stop(s->lifecycle);
    if (s->audio || s->borrowed_audio) audio_pause(s);
    return 1;
}
int d2r_apple_session_try_join(d2r_apple_session *s, int *result) {
    if (!owner(s) || s->completing) return -1;
    int value;
    int joined = d2r_game_session_try_join(s->frames, &value);
    if (joined != 1) return joined;
    s->completing = 1;
    if (s->run && s->fence && !s->fence_done) {
        d2r_apple_completion_status status = s->fence(s, s->fence_user);
        if (status != D2R_APPLE_COMPLETION_READY) {
            s->completing = 0;
            return status == D2R_APPLE_COMPLETION_PENDING ? 0 :
                D2R_APPLE_COMPLETION_FAILED;
        }
        s->fence_done = 1;
    }
    if (s->borrowed_audio && !s->audio_done) {
        s->audio_retiring = 1;
        d2r_apple_completion_status status = s->retire_audio(s, s->audio_user);
        if (status != D2R_APPLE_COMPLETION_READY) {
            s->completing = 0;
            return status == D2R_APPLE_COMPLETION_PENDING ? 0 :
                D2R_APPLE_COMPLETION_FAILED;
        }
        s->audio_done = 1;
    }
    audio_close(s);
    if (s->attached) {
        d2r_apple_user32_input_cancel(s->input);
        s->input->host = NULL;
        s->attached = 0;
    }
    s->completing = 0;
    if (result) *result = value;
    return joined;
}
int d2r_apple_session_poll_completion(d2r_apple_session *s, int *result) {
    if (!owner(s)) return -1;
    if (!s->run) return 0;
    return d2r_apple_session_try_join(s, result);
}
void d2r_apple_session_set_audio_interrupted(d2r_apple_session *s, int interrupted) {
    if (!owner(s)) return;
    s->audio_interrupted = interrupted != 0;
    if (s->audio || s->borrowed_audio) audio_pause(s);
}
int d2r_apple_session_destroy(d2r_apple_session *s) {
    if (!s) return 1;
    if (!owner(s) || s->completing || s->attached ||
        (s->borrowed_audio && !s->audio_done) ||
        (s->run && s->fence && !s->fence_done) ||
        !d2r_game_session_destroy(s->frames)) return 0;
    audio_close(s);
    free(s);
    return 1;
}
