#include "cine_graphics_lock.h"
#include <stdlib.h>

struct d2r_cine_graphics {
    d2r_memory *memory;
    d2r_cine_surface_owner *owner;
    d2r_cine_surface_spec spec;
    d2r_cine_surface_lock current;
    d2r_cine_surface_provider_bridge bridge;
    int closing;
};

d2r_cine_graphics *d2r_cine_graphics_create(d2r_memory *memory,
    const void *context, pthread_mutex_t *gate, const d2r_cine_surface_spec *spec,
    void *clock_context, int (*monotonic_ns)(void *, uint64_t *))
{
    if (!spec || !monotonic_ns) return NULL;
    d2r_cine_graphics *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    g->owner = d2r_cine_surface_owner_create(memory, context, gate);
    if (!g->owner) { free(g); return NULL; }
    if (d2r_cine_surface_owner_allocate(g->owner, spec)) {
        /* Failed allocation has no owner allocation to release. */
        (void)d2r_cine_surface_owner_destroy(g->owner);
        free(g);
        return NULL;
    }
    g->memory = memory;
    g->spec = *spec;
    g->bridge = (d2r_cine_surface_provider_bridge){g->owner, context,
        &g->current, clock_context, monotonic_ns};
    return g;
}

static void put32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

static int publish(void *user, d2r_memory *memory,
    const d2r_cine_copy_destination *destination)
{
    uint32_t record = *(const uint32_t *)user;
    uint64_t end = (uint64_t)record + 20;
    uint64_t pixel_end = (uint64_t)destination->address + destination->capacity;
    if (end > UINT64_C(0x100000000) ||
        ((uint64_t)record < pixel_end && destination->address < end) ||
        !d2r_mem_can_access(memory, record, 20, D2R_PROT_READ | D2R_PROT_WRITE))
        return -1;
    uint8_t *bytes = d2r_mem_host_ptr(memory, record, 20);
    if (!bytes) return -1;
    /* Both checks and both writes share the owner's arena gate. No fallible
     * operation follows the first write; byte stores also permit unalignment. */
    put32(bytes + 4, destination->address);
    put32(bytes + 8, (uint32_t)destination->pitch);
    return 0;
}

int d2r_cine_graphics_lock_publish(d2r_cine_graphics *g, const void *context,
    uint32_t record)
{
    if (!g || g->closing || g->current.owner) return -1;
    d2r_cine_surface_lock pending = {0};
    if (d2r_cine_surface_owner_lock(g->owner, context, &pending)) return -1;
    int result = -1;
    int admitted = d2r_cine_surface_owner_with_locked_destination(g->owner,
        context, pending, g->memory, g->spec.base, g->spec.pitch,
        publish, &record, &result);
    if (admitted || result) {
        (void)d2r_cine_surface_owner_unlock(g->owner, context, pending);
        g->current = (d2r_cine_surface_lock){0};
        return -1;
    }
    g->current = pending;
    return 0;
}

int d2r_cine_graphics_unlock(d2r_cine_graphics *g, const void *context)
{
    if (!g) return -1;
    int result = d2r_cine_surface_owner_unlock(g->owner, context, g->current);
    g->current = (d2r_cine_surface_lock){0};
    return result;
}

int d2r_cine_graphics_release(d2r_cine_graphics *g)
{
    if (!g) return -1;
    g->current = (d2r_cine_surface_lock){0};
    return d2r_cine_surface_owner_release(g->owner);
}

int d2r_cine_graphics_resize(d2r_cine_graphics *g,
    const d2r_cine_surface_spec *spec)
{
    if (!g || g->closing) return -1;
    if (d2r_cine_graphics_release(g)) return -1;
    if (d2r_cine_surface_owner_allocate(g->owner, spec)) return -1;
    g->spec = *spec;
    return 0;
}

d2r_cine_playback_services d2r_cine_graphics_services(d2r_cine_graphics *g)
{
    return d2r_cine_surface_provider_bridge_services(g ? &g->bridge : NULL);
}

int d2r_cine_graphics_close(d2r_cine_graphics *g)
{
    if (!g) return -1;
    g->closing = 1;
    g->current = (d2r_cine_surface_lock){0};
    return d2r_cine_surface_owner_close(g->owner);
}

int d2r_cine_graphics_destroy(d2r_cine_graphics *g)
{
    if (!g) return 0;
    if (d2r_cine_graphics_close(g) || d2r_cine_surface_owner_destroy(g->owner))
        return -1;
    free(g);
    return 0;
}
