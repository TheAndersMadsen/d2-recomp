#define _POSIX_C_SOURCE 200809L
#include "apple_lifecycle.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>

typedef struct fixture { d2r_apple_lifecycle *state; atomic_int saves, returned; } fixture;
static int save(void *user) {
    fixture *f = user;
    /* Reentrant snapshot proves no gate lock is held during game save. */
    d2r_apple_lifecycle_status s;
    d2r_apple_lifecycle_snapshot(f->state, &s);
    atomic_fetch_add(&f->saves, 1);
    return 7;
}
static void *worker(void *user) {
    fixture *f = user;
    int running = d2r_apple_lifecycle_checkpoint(f->state);
    atomic_store(&f->returned, running ? 1 : 2);
    return NULL;
}
static void wait_parked(fixture *f) {
    for (int i = 0; i < 2000; ++i) {
        d2r_apple_lifecycle_status s;
        d2r_apple_lifecycle_snapshot(f->state, &s);
        if (s.parked) return;
        struct timespec tick = {0, 1000000}; nanosleep(&tick, NULL);
    }
    assert(!"worker did not park");
}
int main(void) {
    fixture f = {0};
    f.state = d2r_apple_lifecycle_create(save, &f); assert(f.state);
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_BACKGROUND, 1);
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_BACKGROUND, 1);
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_AUDIO, 1);
    pthread_t t; assert(!pthread_create(&t, NULL, worker, &f));
    wait_parked(&f); assert(atomic_load(&f.saves) == 1);
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_BACKGROUND, 0);
    wait_parked(&f); assert(atomic_load(&f.returned) == 0);
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_AUDIO, 0);
    assert(!pthread_join(t, NULL)); assert(atomic_load(&f.returned) == 1);
    /* Background+foreground before the next safe point still saves. */
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_BACKGROUND, 1);
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_BACKGROUND, 0);
    assert(d2r_apple_lifecycle_checkpoint(f.state)); assert(atomic_load(&f.saves) == 2);
    d2r_apple_lifecycle_status s; d2r_apple_lifecycle_snapshot(f.state, &s);
    assert(s.save_requested == 2 && s.save_completed == 2 && s.save_result == 7);
    atomic_store(&f.returned, 0);
    d2r_apple_lifecycle_pause(f.state, D2R_APPLE_PAUSE_IMPORT, 1);
    assert(!pthread_create(&t, NULL, worker, &f)); wait_parked(&f);
    d2r_apple_lifecycle_stop(f.state); assert(!pthread_join(t, NULL));
    assert(atomic_load(&f.returned) == 2);
    d2r_apple_lifecycle_destroy(f.state);
    puts("apple cooperative lifecycle: PASS (save before pause, overlap, rapid resume, stop wakes worker)");
    return 0;
}
