#include "cine_surface_owner.h"
#include <stddef.h>
#include <stdlib.h>

struct d2r_cine_surface_owner {
    d2r_mem_owner lifetime;
    pthread_mutex_t *gate;
    d2r_memory *memory;
    const void *context;
    d2r_cine_surface_spec spec;
    pthread_t thread;
    uint64_t epoch, allocation, lock;
    int allocated, active;
};

static int valid_spec(const d2r_cine_surface_spec *s)
{
    return s && s->base && !(s->base & 4095u) && s->capacity &&
        s->capacity <= D2R_CINE_COPY_LIMIT && s->width && s->height &&
        s->pitch > 0 && (uint64_t)s->width * 4u <= (uint32_t)s->pitch &&
        (uint64_t)s->height * (uint32_t)s->pitch <= s->capacity &&
        (uint64_t)s->base + s->capacity <= UINT64_C(0x100000000) &&
        s->format == D2R_CINE_SURFACE_PACKED32 &&
        s->orientation == D2R_CINE_SURFACE_TOP_DOWN && !s->dimension_mode;
}

/* Invoked by arena destruction WITH the external gate already held. */
static void arena_gone(d2r_mem_owner *lifetime)
{
    d2r_cine_surface_owner *o = (d2r_cine_surface_owner *)
        ((char *)lifetime - offsetof(d2r_cine_surface_owner, lifetime));
    o->active = o->allocated = 0;
    o->memory = NULL;
}

static int usable(d2r_cine_surface_owner *o)
{
    return o->memory && o->allocated && valid_spec(&o->spec) &&
        d2r_mem_is_arena(o->memory) && !d2r_mem_failed(o->memory) &&
        d2r_mem_can_access(o->memory, o->spec.base, o->spec.capacity,
                           D2R_PROT_READ | D2R_PROT_WRITE);
}

static int matches(d2r_cine_surface_owner *o, const void *context,
                   d2r_cine_surface_lock token)
{
    return o->active && context == o->context && token.owner == o &&
        token.allocation == o->allocation && token.lock == o->lock &&
        pthread_equal(pthread_self(), o->thread);
}

d2r_cine_surface_owner *d2r_cine_surface_owner_create(d2r_memory *memory,
    const void *context, pthread_mutex_t *gate)
{
    if (!memory || !context || !gate) return NULL;
    d2r_cine_surface_owner *o = calloc(1, sizeof *o);
    if (!o) return NULL;
    pthread_mutex_lock(gate);
    if (!d2r_mem_is_arena(memory) || d2r_mem_failed(memory)) {
        pthread_mutex_unlock(gate);
        free(o);
        return NULL;
    }
    o->gate = gate;
    o->context = context;
    o->memory = memory;
    o->lifetime.release = arena_gone;
    d2r_mem_attach_owner(memory, &o->lifetime);
    pthread_mutex_unlock(gate);
    return o;
}

int d2r_cine_surface_owner_allocate(d2r_cine_surface_owner *o,
    const d2r_cine_surface_spec *spec)
{
    if (!o || !valid_spec(spec)) return -1;
    const d2r_cine_surface_spec s = *spec;
    int rc = -1;
    pthread_mutex_lock(o->gate);
    if (o->memory && !o->allocated && o->epoch != UINT64_MAX &&
        d2r_mem_is_free(o->memory, s.base, s.capacity) &&
        d2r_mem_map(o->memory, s.base, s.capacity,
                    D2R_PROT_READ | D2R_PROT_WRITE) == 0) {
        o->spec = s;
        o->allocation = ++o->epoch;
        o->allocated = 1;
        rc = 0;
    }
    pthread_mutex_unlock(o->gate);
    return rc;
}

int d2r_cine_surface_owner_lock(d2r_cine_surface_owner *o, const void *context,
    d2r_cine_surface_lock *out)
{
    if (!o || !out) return -1;
    int rc = -1;
    pthread_mutex_lock(o->gate);
    if (context == o->context && !o->active && usable(o) && o->epoch != UINT64_MAX) {
        o->lock = ++o->epoch;
        o->thread = pthread_self();
        o->active = 1;
        *out = (d2r_cine_surface_lock){o, o->allocation, o->lock};
        rc = 0;
    }
    pthread_mutex_unlock(o->gate);
    return rc;
}

int d2r_cine_surface_owner_unlock(d2r_cine_surface_owner *o, const void *context,
    d2r_cine_surface_lock token)
{
    if (!o) return -1;
    pthread_mutex_lock(o->gate);
    int rc = matches(o, context, token) ? 0 : -1;
    if (!rc) o->active = 0;
    pthread_mutex_unlock(o->gate);
    return rc;
}

int d2r_cine_surface_owner_with_locked_destination(d2r_cine_surface_owner *o,
    const void *context, d2r_cine_surface_lock token, d2r_memory *memory,
    uint32_t address, int32_t pitch, d2r_cine_surface_use_fn use, void *user,
    int *use_result)
{
    if (!o || !use || !use_result) return -1;
    int rc = -1;
    pthread_mutex_lock(o->gate);
    if (memory == o->memory && matches(o, context, token) && usable(o) &&
        address == o->spec.base && pitch == o->spec.pitch) {
        const d2r_cine_copy_destination d = {o->spec.base, o->spec.capacity,
            o->spec.width, o->spec.height, o->spec.pitch};
        *use_result = use(user, o->memory, &d);
        rc = 0;
    }
    pthread_mutex_unlock(o->gate);
    return rc;
}

static int release_locked(d2r_cine_surface_owner *o)
{
    o->active = 0;
    if (!o->allocated) return 0;
    if (d2r_mem_unmap(o->memory, o->spec.base, o->spec.capacity)) return -1;
    o->allocated = 0;
    return 0;
}

int d2r_cine_surface_owner_protect(d2r_cine_surface_owner *o, int protection)
{
    if (!o) return -1;
    pthread_mutex_lock(o->gate);
    o->active = 0;
    int rc = o->memory && o->allocated ?
        d2r_mem_protect(o->memory, o->spec.base, o->spec.capacity, protection) : -1;
    pthread_mutex_unlock(o->gate);
    return rc;
}

int d2r_cine_surface_owner_release(d2r_cine_surface_owner *o)
{
    if (!o) return -1;
    pthread_mutex_lock(o->gate);
    int rc = release_locked(o);
    pthread_mutex_unlock(o->gate);
    return rc;
}

int d2r_cine_surface_owner_close(d2r_cine_surface_owner *o)
{
    if (!o) return -1;
    pthread_mutex_lock(o->gate);
    int rc = release_locked(o);
    if (!rc && o->memory) {
        d2r_mem_detach_owner(o->memory, &o->lifetime);
        o->memory = NULL;
    }
    pthread_mutex_unlock(o->gate);
    return rc;
}

int d2r_cine_surface_owner_destroy(d2r_cine_surface_owner *o)
{
    if (!o) return 0;
    if (d2r_cine_surface_owner_close(o)) return -1;
    free(o);
    return 0;
}
