#ifndef D2R_CINE_SURFACE_OWNER_H
#define D2R_CINE_SURFACE_OWNER_H
#include <pthread.h>
#include "cine_frame_copy.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Explicit host-only owner; does not install playback or implement Glide.
 * gate is a normal, nonrecursive mutex shared by ALL arena users that mutate
 * mappings/protection or destroy the arena. They must hold it throughout those
 * operations. Do not call this API while holding gate. Gate/context outlive
 * owner; owner destruction requires all API callers quiescent. Arena teardown
 * under gate is supported and invalidates the owner via an attached hook.
 * Other users must never unmap/remap this owner's allocation (use release).
 * Queries/raw pixel accesses also require the arena's external discipline. */
typedef struct d2r_cine_surface_owner d2r_cine_surface_owner;
#define D2R_CINE_SURFACE_PACKED32 1u
#define D2R_CINE_SURFACE_TOP_DOWN 1u
typedef struct d2r_cine_surface_spec {
    uint32_t base, capacity, width, height;
    int32_t pitch;
    uint32_t format, orientation, dimension_mode;
} d2r_cine_surface_spec;
typedef struct d2r_cine_surface_lock {
    const d2r_cine_surface_owner *owner;
    uint64_t allocation, lock;
} d2r_cine_surface_lock;
typedef int (*d2r_cine_surface_use_fn)(void *user, d2r_memory *memory,
    const d2r_cine_copy_destination *destination);

d2r_cine_surface_owner *d2r_cine_surface_owner_create(d2r_memory *memory,
    const void *context, pthread_mutex_t *gate);
/* One allocation at a time, on previously free guest pages. Exact requested
 * capacity is recorded only after map succeeds; page rounding is not capacity.
 * base must be page aligned and nonzero. Spec is trusted native input, never
 * guest lock words/movie geometry. Failure leaves no usable lock. */
int d2r_cine_surface_owner_allocate(d2r_cine_surface_owner *,
    const d2r_cine_surface_spec *);
/* Lock and use must execute on the same pthread and exact context. All output
 * parameters are untouched on rejection. Each lock gets a nonwrapping epoch. */
int d2r_cine_surface_owner_lock(d2r_cine_surface_owner *, const void *context,
    d2r_cine_surface_lock *out);
int d2r_cine_surface_owner_unlock(d2r_cine_surface_owner *, const void *context,
    d2r_cine_surface_lock);
/* 0 callback ran exactly once, *use_result receives its arbitrary return value;
 * -1 rejection, callback never ran, *use_result untouched. Descriptor is
 * borrowed through callback return. No reentry, longjmp, cancellation, arena
 * destruction or mapping/protection mutation inside callback. */
int d2r_cine_surface_owner_with_locked_destination(d2r_cine_surface_owner *,
    const void *context, d2r_cine_surface_lock, d2r_memory *,
    uint32_t address, int32_t pitch, d2r_cine_surface_use_fn, void *user,
    int *use_result);
/* Administrative invalidation may run on another thread; waits for scoped use.
 * Release invalidates lock BEFORE unmap. Unmap failure retains allocation for
 * retry and never reactivates lock. Protect similarly invalidates first. */
int d2r_cine_surface_owner_protect(d2r_cine_surface_owner *, int protection);
int d2r_cine_surface_owner_release(d2r_cine_surface_owner *);
/* Close releases storage and detaches. On failure retains owner for retry.
 * Closed/dead owner rejects use, even with a stale arena argument. */
int d2r_cine_surface_owner_close(d2r_cine_surface_owner *);
/* Calls close; on failure retains pointer. Requires quiescent API callers. */
int d2r_cine_surface_owner_destroy(d2r_cine_surface_owner *);
#ifdef __cplusplus
}
#endif
#endif
