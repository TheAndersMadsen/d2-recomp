/* Cooperative pause gate. No native thread is suspended while holding locks. */
#ifndef D2R_APPLE_LIFECYCLE_H
#define D2R_APPLE_LIFECYCLE_H
#include <stdint.h>

typedef struct d2r_apple_lifecycle d2r_apple_lifecycle;
enum {
    D2R_APPLE_PAUSE_BACKGROUND = 1u,
    D2R_APPLE_PAUSE_AUDIO = 2u,
    D2R_APPLE_PAUSE_IMPORT = 4u
};
typedef int (*d2r_apple_save_fn)(void *user);
typedef struct d2r_apple_lifecycle_status {
    unsigned reasons;
    int parked, stopping, save_result;
    uint64_t save_requested, save_completed;
} d2r_apple_lifecycle_status;

d2r_apple_lifecycle *d2r_apple_lifecycle_create(d2r_apple_save_fn save, void *user);
/* Call only after every checkpoint caller has returned and joined. */
void d2r_apple_lifecycle_destroy(d2r_apple_lifecycle *state);
/* Nonblocking; repeated background notifications request only one save.
 * A quick foreground return does not discard an outstanding save request. */
void d2r_apple_lifecycle_pause(d2r_apple_lifecycle *state, unsigned reason, int pause);
void d2r_apple_lifecycle_stop(d2r_apple_lifecycle *state);
/* GAME OWNER THREAD ONLY, at a boundary with no runtime locks held. Runs
 * the save callback here BEFORE parking; returns 0 after stop. Save absence
 * is reported as -1, never as success. This is a hook, not a D2 save routine.
 * Other guest threads need their own coordinated host safe-point policy. */
int d2r_apple_lifecycle_checkpoint(d2r_apple_lifecycle *state);
int d2r_apple_lifecycle_wait_parked(d2r_apple_lifecycle *state,
                                    uint32_t timeout_ms);
void d2r_apple_lifecycle_snapshot(d2r_apple_lifecycle *state,
                                d2r_apple_lifecycle_status *out);
#endif
