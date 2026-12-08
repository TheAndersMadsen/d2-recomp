#ifndef D2R_CINE_GRAPHICS_LOCK_H
#define D2R_CINE_GRAPHICS_LOCK_H
#include "cine_surface_provider_bridge.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_cine_graphics d2r_cine_graphics;
/* Host-only, opt-in allocation/publication context, NOT a Glide implementation.
 * spec reserves an explicit dedicated free guest range; no default address or
 * movie-derived geometry. context, gate, clock state outlive this object.
 * All graphics/provider calls require external serialization and quiescence
 * for destruction. Lock/copy/unlock run on the same pthread and exact context.
 * ALL arena mutation/destruction actors use the owner's shared gate. Never
 * enter these APIs while holding gate; no callback reentry or nonlocal exit.
 * The clock callback runs outside the surface pin. */
d2r_cine_graphics *d2r_cine_graphics_create(d2r_memory *, const void *context,
    pthread_mutex_t *gate, const d2r_cine_surface_spec *,
    void *clock_context, int (*monotonic_ns)(void *, uint64_t *));
/* Validates the complete 20-byte record RW and disjoint from exact pixel
 * capacity inside an owner scope. Writes only little-endian +4 base/+8 pitch;
 * preserves +0/+12/+16. Does not interpret record size or claim Glide ABI.
 * Stages token until publication succeeds. Failure after acquisition attempts
 * unlock and leaves no published host token. Duplicate-lock rejection preserves
 * the existing lock. Guest words may remain stale after invalidation: they are
 * never authority for a copy. */
int d2r_cine_graphics_lock_publish(d2r_cine_graphics *, const void *context,
    uint32_t record);
/* Always clears the host token, returning the actual owner unlock result.
 * A wrong-context/thread unlock may leave the owner locked; release/resize or
 * close is required to invalidate it before reuse. */
int d2r_cine_graphics_unlock(d2r_cine_graphics *, const void *context);
int d2r_cine_graphics_release(d2r_cine_graphics *);
/* Destructive reset: invalidates/releases old storage before new allocation.
 * Failure retains context for retry, never reactivates the previous lock. */
int d2r_cine_graphics_resize(d2r_cine_graphics *, const d2r_cine_surface_spec *);
/* Borrowed services and internal bridge/token storage remain alive through
 * provider destruction. Do not mutate services.context or its pointees.
 * Provider object range must be separate. This does not create/install one. */
d2r_cine_playback_services d2r_cine_graphics_services(d2r_cine_graphics *);
/* Close invalidates immediately; retain on failure and retry. Even after a
 * successful close the bridge stays alive but rejects copy. Quiesce/uninstall
 * callbacks and destroy provider BEFORE graphics destruction. */
int d2r_cine_graphics_close(d2r_cine_graphics *);
int d2r_cine_graphics_destroy(d2r_cine_graphics *);
#ifdef __cplusplus
}
#endif
#endif
