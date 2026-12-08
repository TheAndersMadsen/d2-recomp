#include "cine_surface_provider_bridge.h"

typedef struct surface_scope {
    d2r_cine_surface_use use;
    void *user;
} surface_scope;

static int use_destination(void *v, d2r_memory *memory,
                           const d2r_cine_copy_destination *destination)
{
    surface_scope *scope = v;
    (void)memory; /* Owner has already checked the requested arena identity. */
    return scope->use(scope->user, destination);
}

static int with_surface(void *v, d2r_memory *memory, uint32_t address,
                        int32_t pitch, d2r_cine_surface_use use, void *user)
{
    d2r_cine_surface_provider_bridge *bridge = v;
    if (!bridge->owner || !bridge->owner_context || !bridge->current_lock || !use)
        return -1;
    surface_scope scope = {use, user};
    int nested_result;
    /* Return admission status, NOT nested_result: the provider retains its
     * copy result. The owner releases its pin even when use reports failure. */
    return d2r_cine_surface_owner_with_locked_destination(bridge->owner,
        bridge->owner_context, *bridge->current_lock, memory, address, pitch,
        use_destination, &scope, &nested_result);
}

static int monotonic_ns(void *v, uint64_t *out)
{
    d2r_cine_surface_provider_bridge *bridge = v;
    return bridge->monotonic_ns ?
        bridge->monotonic_ns(bridge->clock_context, out) : -1;
}

d2r_cine_playback_services d2r_cine_surface_provider_bridge_services(
    d2r_cine_surface_provider_bridge *bridge)
{
    if (!bridge || !bridge->owner || !bridge->owner_context ||
        !bridge->current_lock || !bridge->monotonic_ns)
        return (d2r_cine_playback_services){0};
    return (d2r_cine_playback_services){bridge, monotonic_ns, with_surface};
}
