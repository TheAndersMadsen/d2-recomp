#ifndef D2R_CINE_PLAYBACK_PROVIDER_H
#define D2R_CINE_PLAYBACK_PROVIDER_H
#include "cine_binding.h"
#include "cine_frame_copy.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_cine_playback_provider d2r_cine_playback_provider;
typedef int (*d2r_cine_surface_use)(void *user,
    const d2r_cine_copy_destination *destination);
typedef struct d2r_cine_playback_services {
    void *context;
    /* Return zero and nanoseconds on success, -1 on failure. */
    int (*monotonic_ns)(void *, uint64_t *);
    /* Trusted synchronous scoped lease, NOT a guest descriptor lookup.
     * On success call use exactly once and return zero; on failure return -1
     * without calling use. Keep storage/mappings and descriptor stable until
     * use returns, and release every pin before returning. Never retain use
     * or user. The return value of use is the copy result (0/-1).
     * Owner must validate arena lifetime, active lock/context/generation,
     * exact base and pitch, top-down packed 32-bit mode-zero storage. Capacity
     * and visible geometry come from the allocation owner, NEVER movie height,
     * mapped page extent, guest lock words or guessed pitch*height. Serialize
     * unlock/resize/reset/reuse/protection/arena teardown with the whole use.
     * No reentry, longjmp, concurrent guest execution or asynchronous use. */
    int (*with_surface)(void *, d2r_memory *, uint32_t address, int32_t pitch,
                        d2r_cine_surface_use use, void *user);
} d2r_cine_playback_services;

/* Requires D2R_CINE_BINDING_PLAYBACK and the real decoder linkage. Owns a new
 * playback binding; inherits its dedicated range and monotonically consumed
 * slot contract. Copies services; its context must outlive provider.
 * Does not register imports or install callbacks. No graphics owner is supplied. */
d2r_cine_playback_provider *d2r_cine_playback_provider_create(d2r_memory *,
    uint32_t base, uint32_t slots, size_t max_bytes,
    const d2r_cine_playback_services *);
/* Install this complete table explicitly with d2r_audio_set_bink_playback.
 * NULL provider returns an invalid all-zero table. Setter rejection preserves
 * the old installation. Quiesce guest threads for all setup/teardown. */
d2r_bink_playback d2r_cine_playback_provider_callbacks(d2r_cine_playback_provider *);
/* Uninstall callbacks BEFORE destroy (setter is global and has no owner query).
 * On -1 retains provider for retry; binding releases decoder resources once.
 * Arena destruction first is allowed, but no callbacks may run afterwards. */
int d2r_cine_playback_provider_destroy(d2r_cine_playback_provider *);
#ifdef __cplusplus
}
#endif
#endif
