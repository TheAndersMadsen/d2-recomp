#include "apple_lifecycle.h"
#include <pthread.h>
#include <stdlib.h>

struct d2r_apple_lifecycle {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    d2r_apple_lifecycle_status status;
    d2r_apple_save_fn save;
    void *user;
};

d2r_apple_lifecycle *d2r_apple_lifecycle_create(d2r_apple_save_fn save, void *user) {
    d2r_apple_lifecycle *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (pthread_mutex_init(&s->lock, NULL)) { free(s); return NULL; }
    if (pthread_cond_init(&s->wake, NULL)) {
        pthread_mutex_destroy(&s->lock); free(s); return NULL;
    }
    s->save = save;
    s->user = user;
    s->status.save_result = -1;
    return s;
}

void d2r_apple_lifecycle_destroy(d2r_apple_lifecycle *s) {
    if (!s) return;
    pthread_cond_destroy(&s->wake);
    pthread_mutex_destroy(&s->lock);
    free(s);
}

void d2r_apple_lifecycle_pause(d2r_apple_lifecycle *s, unsigned reason, int pause) {
    if (!s) return;
    reason &= D2R_APPLE_PAUSE_BACKGROUND | D2R_APPLE_PAUSE_AUDIO | D2R_APPLE_PAUSE_IMPORT;
    pthread_mutex_lock(&s->lock);
    if (pause) {
        if ((reason & D2R_APPLE_PAUSE_BACKGROUND) &&
            !(s->status.reasons & D2R_APPLE_PAUSE_BACKGROUND))
            ++s->status.save_requested;
        s->status.reasons |= reason;
    } else s->status.reasons &= ~reason;
    pthread_cond_broadcast(&s->wake);
    pthread_mutex_unlock(&s->lock);
}

void d2r_apple_lifecycle_stop(d2r_apple_lifecycle *s) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    s->status.stopping = 1;
    pthread_cond_broadcast(&s->wake);
    pthread_mutex_unlock(&s->lock);
}

int d2r_apple_lifecycle_checkpoint(d2r_apple_lifecycle *s) {
    if (!s) return 0;
    pthread_mutex_lock(&s->lock);
    while (!s->status.stopping) {
        if (s->status.save_completed != s->status.save_requested) {
            uint64_t request = s->status.save_requested;
            pthread_mutex_unlock(&s->lock);
            int result = s->save ? s->save(s->user) : -1;
            pthread_mutex_lock(&s->lock);
            s->status.save_result = result;
            s->status.save_completed = request;
            continue;
        }
        if (!s->status.reasons) break;
        s->status.parked = 1;
        pthread_cond_wait(&s->wake, &s->lock);
    }
    s->status.parked = 0;
    int running = !s->status.stopping;
    pthread_mutex_unlock(&s->lock);
    return running;
}

void d2r_apple_lifecycle_snapshot(d2r_apple_lifecycle *s,
                                d2r_apple_lifecycle_status *out) {
    if (!s || !out) return;
    pthread_mutex_lock(&s->lock);
    *out = s->status;
    pthread_mutex_unlock(&s->lock);
}
