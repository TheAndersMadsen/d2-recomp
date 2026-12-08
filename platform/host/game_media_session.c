#include "game_media_session.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

struct d2r_game_media_session {
    pthread_t thread;
    d2r_game_audio_binding *audio;
    d2r_target *targets;
    d2r_game_runtime *runtime; /* borrowed after adoption, owned before it */
    d2r_apple_session *session; /* non-NULL only before adoption */
    d2r_game_runtime_session *composed;
    d2r_game_runtime_session_hooks hooks;
    int ready, driving, closing, aborting, fenced, audio_done, media_done;
    int resources_done, done;
};
static int owner_thread(d2r_game_media_session *o) {
    return o && pthread_equal(o->thread, pthread_self());
}
static int error_result(char *error, size_t size, int rc, const char *text) {
    if (error && size) snprintf(error, size, "%s", text);
    return rc;
}
static int completion(d2r_apple_completion_status s) {
    return s == D2R_APPLE_COMPLETION_READY ? 1 :
        s == D2R_APPLE_COMPLETION_PENDING ? 0 : -2;
}
static d2r_apple_completion_status fence(void *user) {
    d2r_game_media_session *o = user;
    if (!o->fenced) {
        d2r_apple_completion_status s = o->hooks.fence_producers(o->hooks.user);
        if (s != D2R_APPLE_COMPLETION_READY) return s;
        o->fenced = 1;
    }
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status media(void *user) {
    d2r_game_media_session *o = user;
    if (!o->audio_done) {
        int rc = d2r_game_audio_try_close(&o->audio);
        if (rc != 1) return rc == 0 ? D2R_APPLE_COMPLETION_PENDING :
            D2R_APPLE_COMPLETION_FAILED;
        o->audio_done = 1;
    }
    if (!o->media_done) {
        d2r_apple_completion_status s = o->hooks.release_media(o->hooks.user);
        if (s != D2R_APPLE_COMPLETION_READY) return s;
        o->media_done = 1;
    }
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status resources(void *user) {
    d2r_game_media_session *o = user;
    if (!o->resources_done) {
        d2r_apple_completion_status s = o->hooks.release_resources(o->hooks.user);
        if (s != D2R_APPLE_COMPLETION_READY) return s;
        free(o->targets); o->targets = NULL;
        o->resources_done = 1;
    }
    return D2R_APPLE_COMPLETION_READY;
}
int d2r_game_media_session_prepare(d2r_game_media_session **out,
    const d2r_game_media_session_config *c, char *error, size_t size) {
    if (error && size) error[0] = 0;
    if (!out || *out || !c || !c->memory || !c->image || !c->launch ||
        !c->hooks.fence_producers || !c->hooks.release_media ||
        !c->hooks.release_resources ||
        c->approval != D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED ||
        (c->output && (!c->output->open || !c->output->start || !c->output->close)))
        return error_result(error, size, 0, "invalid media configuration/approval");
    d2r_game_media_session *o = calloc(1, sizeof *o);
    if (!o) return error_result(error, size, 0, "media allocation failed");
    o->thread = pthread_self(); o->hooks = c->hooks;
    d2r_game_launch_spec launch = *c->launch;
    if (d2r_game_audio_merge_targets(launch.targets, launch.target_count,
                                    &o->targets, &launch.target_count)) {
        free(o);
        return error_result(error, size, 0, "audio target union rejected");
    }
    launch.targets = o->targets;
    o->session = d2r_apple_session_create(c->destination, c->max_pixels,
                                         c->lifecycle, c->input);
    if (!o->session) {
        free(o->targets); free(o);
        return error_result(error, size, 0, "media session creation failed");
    }
    int prepared = d2r_game_runtime_prepare(&o->runtime, c->memory, c->image,
                                            &launch, error, size);
    if (!o->runtime) {
        /* No runtime globals acquired: leave caller resource ownership intact. */
        (void)d2r_apple_session_destroy(o->session);
        free(o->targets); free(o);
        return 0;
    }
    *out = o; /* From here every failure retains a retriable cleanup owner. */
    if (!prepared) return 0;
    d2r_game_runtime_session_hooks hooks = {fence, media, resources, o};
    d2r_game_runtime *runtime = o->runtime;
    o->composed = d2r_game_runtime_session_adopt(&runtime, &o->session, &hooks);
    if (!o->composed)
        return error_result(error, size, 0, "runtime session adoption failed; abort required");
    o->audio = d2r_game_audio_init(c->memory, D2R_DSOUND_MIX);
    if (!o->audio)
        return error_result(error, size, 0, "audio init failed; abort required");
    if (d2r_game_audio_register(o->audio, c->approval))
        return error_result(error, size, 0, "audio registration failed; abort required");
    if (c->output && d2r_game_audio_attach(o->audio, c->output, c->output_user))
        return error_result(error, size, 0, "audio attachment failed; abort required");
    o->ready = 1;
    return 1;
}
d2r_apple_session *d2r_game_media_session_borrow(d2r_game_media_session *o) {
    return owner_thread(o) && o->ready && !o->aborting && !o->done ?
        d2r_game_runtime_session_borrow(o->composed) : NULL;
}
const d2r_game_launch_spec *d2r_game_media_session_spec(d2r_game_media_session *o) {
    return owner_thread(o) && o->ready && !o->closing ?
        d2r_game_runtime_spec(o->runtime) : NULL;
}
/* Only used when prepare/adopt failed before any session could be exposed or
 * audio initialized. Actual adopted lifecycles always use runtime_session. */
static int abort_before_adoption(d2r_game_media_session *o, char *error, size_t size) {
    if (!d2r_game_runtime_quiesce(o->runtime, error, size)) return -2;
    int rc = completion(fence(o));
    if (rc != 1) return rc;
    rc = completion(media(o));
    if (rc != 1) return rc;
    if (o->session) {
        if (!d2r_apple_session_destroy(o->session)) return -2;
        o->session = NULL;
    }
    if (!d2r_game_runtime_retire(o->runtime, error, size)) return -2;
    rc = completion(resources(o));
    if (rc != 1) return rc;
    return d2r_game_runtime_destroy(&o->runtime) ? 1 : -2;
}
static int drive(d2r_game_media_session *o, int aborting, int *result,
                 char *error, size_t size) {
    if (error && size) error[0] = 0;
    if (!owner_thread(o) || o->driving || (!aborting && (!o->ready || o->aborting)))
        return error_result(error, size, -1, "invalid media owner or lifecycle");
    o->driving = 1; o->closing = 1;
    int rc;
    if (o->composed) {
        rc = aborting ? d2r_game_runtime_session_abort_unstarted(o->composed, error, size) :
            d2r_game_runtime_session_poll(o->composed, result, error, size);
    } else {
        rc = o->done ? 1 : abort_before_adoption(o, error, size);
    }
    if (aborting && rc != -1) o->aborting = 1;
    if (rc == 1) { o->done = 1; o->runtime = NULL; }
    o->driving = 0;
    return rc;
}
int d2r_game_media_session_poll(d2r_game_media_session *o, int *result,
                               char *error, size_t size) {
    return drive(o, 0, result, error, size);
}
int d2r_game_media_session_abort_unstarted(d2r_game_media_session *o,
                                          char *error, size_t size) {
    return drive(o, 1, NULL, error, size);
}
int d2r_game_media_session_destroy(d2r_game_media_session **ptr) {
    if (!ptr) return 0;
    if (!*ptr) return 1;
    d2r_game_media_session *o = *ptr;
    if (!owner_thread(o) || o->driving || !o->done ||
        !d2r_game_runtime_session_destroy(&o->composed)) return 0;
    free(o); *ptr = NULL;
    return 1;
}
