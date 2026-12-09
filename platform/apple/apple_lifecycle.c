#if (defined(__unix__) || defined(__APPLE__)) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "apple_lifecycle.h"
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <time.h>

struct d2r_apple_lifecycle {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    int monotonic;
    d2r_apple_lifecycle_status status;
    d2r_apple_save_fn save;
    void *user;
};

d2r_apple_lifecycle *d2r_apple_lifecycle_create(d2r_apple_save_fn save, void *user) {
    d2r_apple_lifecycle *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (pthread_mutex_init(&s->lock, NULL)) { free(s); return NULL; }
    pthread_condattr_t attr;
    if (pthread_condattr_init(&attr)) {
        pthread_mutex_destroy(&s->lock); free(s); return NULL;
    }
#if !defined(__APPLE__) && defined(_POSIX_CLOCK_SELECTION) && _POSIX_CLOCK_SELECTION >= 0
    if (pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) == 0)
        s->monotonic = 1;
#endif
    int rc = pthread_cond_init(&s->wake, &attr);
    pthread_condattr_destroy(&attr);
    if (rc) {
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
        pthread_cond_broadcast(&s->wake);
        pthread_cond_wait(&s->wake, &s->lock);
    }
    s->status.parked = 0;
    pthread_cond_broadcast(&s->wake);
    int running = !s->status.stopping;
    pthread_mutex_unlock(&s->lock);
    return running;
}

int d2r_apple_lifecycle_wait_parked(d2r_apple_lifecycle *s, uint32_t timeout_ms) {
    if (!s) return 1;
    struct timespec due;
    clock_gettime(s->monotonic ? CLOCK_MONOTONIC : CLOCK_REALTIME, &due);
    uint64_t nsec = (uint64_t)due.tv_nsec + (uint64_t)timeout_ms * 1000000ull;
    due.tv_sec += (time_t)(nsec / 1000000000ull);
    due.tv_nsec = (long)(nsec % 1000000000ull);
    pthread_mutex_lock(&s->lock);
    while (!s->status.parked && !s->status.stopping && s->status.reasons) {
        if (timeout_ms == 0 ||
            pthread_cond_timedwait(&s->wake, &s->lock, &due) == ETIMEDOUT)
            break;
    }
    int ready = s->status.parked || s->status.stopping || !s->status.reasons;
    pthread_mutex_unlock(&s->lock);
    return ready;
}

void d2r_apple_lifecycle_snapshot(d2r_apple_lifecycle *s,
                                d2r_apple_lifecycle_status *out) {
    if (!s || !out) return;
    pthread_mutex_lock(&s->lock);
    *out = s->status;
    pthread_mutex_unlock(&s->lock);
}
