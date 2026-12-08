#include "game_runtime_session.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

struct d2r_game_runtime_session {
    pthread_t thread;
    d2r_game_runtime *runtime;
    d2r_apple_session *session;
    d2r_game_runtime_session_hooks hooks;
    int driving, aborting, fenced, joined, media, retired, released, done;
    int result;
    char fence_error[160];
};
static int owner_thread(const d2r_game_runtime_session *o) {
    return o && pthread_equal(o->thread, pthread_self());
}
static int report(char *error, size_t size, int rc, const char *message) {
    if (error && size) snprintf(error, size, "%s", message);
    return rc;
}
static int status(d2r_apple_completion_status s) {
    return s == D2R_APPLE_COMPLETION_READY ? 1 :
           s == D2R_APPLE_COMPLETION_PENDING ? 0 : -2;
}
static d2r_apple_completion_status fence(d2r_apple_session *s, void *user) {
    d2r_game_runtime_session *o = user;
    if (!owner_thread(o) || !o->driving || s != o->session)
        return D2R_APPLE_COMPLETION_FAILED;
    if (o->fenced) return D2R_APPLE_COMPLETION_READY;
    if (!d2r_game_runtime_quiesce(o->runtime, o->fence_error,
                                  sizeof o->fence_error)) {
        d2r_game_runtime_ledger ledger;
        return d2r_game_runtime_inspect(o->runtime, &ledger) &&
               ledger.thread_group_result == D2R_THREAD_GROUP_BUSY ?
               D2R_APPLE_COMPLETION_PENDING : D2R_APPLE_COMPLETION_FAILED;
    }
    int rc = status(o->hooks.fence_producers(o->hooks.user));
    snprintf(o->fence_error, sizeof o->fence_error, "%s",
             rc == 1 ? "" : "non-group producer fence retained; retry");
    if (rc == 1) o->fenced = 1;
    return (d2r_apple_completion_status)rc;
}
d2r_game_runtime_session *d2r_game_runtime_session_adopt(
    d2r_game_runtime **runtime, d2r_apple_session **session,
    const d2r_game_runtime_session_hooks *hooks) {
    d2r_game_runtime_ledger ledger;
    if (!runtime || !*runtime || !session || !*session || !hooks ||
        !hooks->fence_producers || !hooks->release_media ||
        !hooks->release_resources ||
        !d2r_game_runtime_inspect(*runtime, &ledger) ||
        ledger.phase != D2R_GAME_RUNTIME_PREPARED) return NULL;
    d2r_game_runtime_session *o = calloc(1, sizeof *o);
    if (!o) return NULL;
    o->thread = pthread_self(); o->runtime = *runtime;
    o->session = *session; o->hooks = *hooks;
    if (!d2r_apple_session_set_completion_fence(*session, fence, o)) {
        free(o); return NULL;
    }
    *runtime = NULL; *session = NULL;
    return o;
}
d2r_apple_session *d2r_game_runtime_session_borrow(d2r_game_runtime_session *o) {
    return owner_thread(o) && !o->aborting ? o->session : NULL;
}
int d2r_game_runtime_session_stop(d2r_game_runtime_session *o, uint32_t code) {
    if (!owner_thread(o) || o->driving || o->aborting || o->joined ||
        !o->session || o->done) return 0;
    (void)d2r_game_runtime_request_stop(o->runtime, code);
    return d2r_apple_session_stop(o->session);
}
static int cleanup(d2r_game_runtime_session *o, char *error, size_t size) {
    int rc;
    if (!o->media) {
        rc = status(o->hooks.release_media(o->hooks.user));
        if (rc != 1) return report(error, size, rc, "media release retained; retry");
        o->media = 1;
    }
    if (o->session) {
        if (!d2r_apple_session_destroy(o->session))
            return report(error, size, -2, "session destruction retained; retry");
        o->session = NULL;
    }
    if (!o->retired) {
        if (!d2r_game_runtime_retire(o->runtime, error, size)) return -2;
        o->retired = 1;
    }
    if (!o->released) {
        rc = status(o->hooks.release_resources(o->hooks.user));
        if (rc != 1) return report(error, size, rc, "resource release retained; retry");
        o->released = 1;
    }
    if (!d2r_game_runtime_destroy(&o->runtime))
        return report(error, size, -2, "runtime destruction retained; retry");
    o->done = 1;
    return 1;
}
static int drive(d2r_game_runtime_session *o, int aborting, int *result,
                 char *error, size_t size) {
    if (error && size) error[0] = 0;
    if (!owner_thread(o) || o->driving || (o->aborting && !aborting))
        return report(error, size, -1, "invalid, wrong-thread or recursive owner");
    if (aborting && o->joined && !o->aborting)
        return report(error, size, -1, "session already started; poll completion");
    if (o->done) {
        if (result) *result = o->result;
        return 1;
    }
    if (aborting && !o->aborting) {
        if (o->joined || !d2r_apple_session_set_completion_fence(o->session, fence, o))
            return report(error, size, -1, "session already started; poll completion");
        o->aborting = 1;
    }
    if (o->session && d2r_apple_session_stopping(o->session))
        (void)d2r_game_runtime_request_stop(o->runtime, 0);
    o->driving = 1;
    int rc = 1;
    if (!o->joined) {
        if (aborting) {
            rc = status(fence(o->session, o));
            if (rc == 1) rc = d2r_apple_session_try_join(o->session, &o->result);
        } else {
            rc = d2r_apple_session_poll_completion(o->session, &o->result);
        }
        if (rc == 1) o->joined = 1;
        else report(error, size, rc, o->fence_error[0] ? o->fence_error :
                    "primary session pending or join failed; retained");
    }
    if (rc == 1) rc = cleanup(o, error, size);
    o->driving = 0;
    if (rc == 1 && result) *result = o->result;
    return rc;
}
int d2r_game_runtime_session_poll(d2r_game_runtime_session *o, int *result,
                                  char *error, size_t size) {
    return drive(o, 0, result, error, size);
}
int d2r_game_runtime_session_abort_unstarted(d2r_game_runtime_session *o,
                                             char *error, size_t size) {
    return drive(o, 1, NULL, error, size);
}
int d2r_game_runtime_session_destroy(d2r_game_runtime_session **ptr) {
    if (!ptr) return 0;
    if (!*ptr) return 1;
    if (!owner_thread(*ptr) || (*ptr)->driving || !(*ptr)->done) return 0;
    free(*ptr); *ptr = NULL;
    return 1;
}
