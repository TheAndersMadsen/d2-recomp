#ifndef D2R_CINE_SURFACE_PROVIDER_BRIDGE_H
#define D2R_CINE_SURFACE_PROVIDER_BRIDGE_H
#include "cine_playback_provider.h"
#include "cine_surface_owner.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Borrowed host state, never guest lock words. Keep this struct, owner, context,
 * current_lock storage and clock context alive through provider destruction.
 * The native lock publisher updates current_lock after owner_lock succeeds;
 * clear it after unlock/invalidation. Owner validation rejects stale tokens.
 * All bridge/provider calls and updates to these fields must be externally
 * serialized. Lock/use must run on the owner's locking pthread. Administrative
 * owner invalidation may run concurrently under its shared arena gate.
 * No reentry, cancellation, longjmp or asynchronous use. The owner's full arena
 * gate discipline still applies to every mapping/protection/teardown actor. */
typedef struct d2r_cine_surface_provider_bridge {
    d2r_cine_surface_owner *owner;
    const void *owner_context;
    const d2r_cine_surface_lock *current_lock;
    void *clock_context;
    int (*monotonic_ns)(void *, uint64_t *);
} d2r_cine_surface_provider_bridge;

/* Returns a borrowed services table for explicit provider creation; NULL or
 * incomplete configuration returns an invalid all-zero table. Does not allocate,
 * lock, publish guest state, register imports or install playback callbacks.
 * Each surface call reads the current token and obtains its descriptor only
 * inside the owner scope. No capacity/geometry is inferred or cached.
 * Quiesce callers, uninstall playback, destroy provider (retain on failure),
 * then destroy owner/bridge state. Owner close/invalidation before provider
 * destruction is safe while owner storage remains alive; subsequent copy fails.
 * Arena-first teardown requires the gate and no subsequent provider callbacks. */
d2r_cine_playback_services d2r_cine_surface_provider_bridge_services(
    d2r_cine_surface_provider_bridge *bridge);
#ifdef __cplusplus
}
#endif
#endif
