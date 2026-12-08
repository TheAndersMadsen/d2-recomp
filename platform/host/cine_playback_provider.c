#include "cine_playback_provider.h"
#include <stdlib.h>
#ifndef D2R_CINE_BINDING_PLAYBACK
#error "cine playback provider requires D2R_CINE_BINDING_PLAYBACK"
#endif

struct d2r_cine_playback_provider {
    d2r_cine_binding *binding;
    d2r_bink_lifecycle lifecycle;
    d2r_cine_playback_services services;
    uint64_t last_ns;
    int has_time;
};
static uint32_t provider_open(void *v, d2r_memory *m, uint32_t f, uint32_t flags) {
    d2r_cine_playback_provider *p = v;
    return p->lifecycle.open(p->lifecycle.context, m, f, flags);
}
static void provider_close(void *v, d2r_memory *m, uint32_t o) {
    d2r_cine_playback_provider *p = v;
    p->lifecycle.close(p->lifecycle.context, m, o);
}
static int read_time(d2r_cine_playback_provider *p, d2r_memory *m,
                     uint32_t o, uint64_t *now) {
    d2r_cine_session_metadata metadata;
    /* Validate ownership before calling external services. */
    if (d2r_cine_binding_metadata(p->binding, m, o, &metadata) ||
        p->services.monotonic_ns(p->services.context, now) != 0 ||
        (p->has_time && *now < p->last_ns)) return -1;
    p->last_ns = *now;
    p->has_time = 1;
    return 0;
}
static int provider_frame(void *v, d2r_memory *m, uint32_t o) {
    d2r_cine_playback_provider *p = v;
    uint64_t now = 0;
    if (read_time(p, m, o, &now)) return -1;
    return d2r_cine_binding_do_frame(p->binding, m, o, now) ==
        D2R_CINE_SESSION_OK ? 0 : -1;
}
static int provider_wait(void *v, d2r_memory *m, uint32_t o) {
    d2r_cine_playback_provider *p = v;
    uint64_t now = 0;
    if (read_time(p, m, o, &now)) return -1;
    return d2r_cine_binding_wait(p->binding, m, o, now);
}
static int provider_next(void *v, d2r_memory *m, uint32_t o) {
    d2r_cine_playback_provider *p = v;
    d2r_cine_session_result rc = d2r_cine_binding_next(p->binding, m, o);
    return rc == D2R_CINE_SESSION_OK ? 0 : rc == D2R_CINE_SESSION_END ? 1 : -1;
}
typedef struct copy_scope {
    d2r_cine_playback_provider *provider;
    d2r_memory *memory;
    uint32_t object, address, height, x, y, flags;
    int32_t pitch;
    unsigned calls;
    int result;
} copy_scope;
static int copy_surface(void *v, const d2r_cine_copy_destination *d) {
    copy_scope *s = v;
    if (s->calls++) { s->result = -1; return -1; }
    /* Check complete owner-supplied extent even when the copy rectangle is
     * small. These checks do not authenticate a dishonest resolver. */
    if (!d || d->address != s->address || d->pitch != s->pitch ||
        d->pitch <= 0 || !d->width || !d->height || !d->capacity ||
        d->capacity > D2R_CINE_COPY_LIMIT ||
        (uint64_t)d->width * 4 > (uint32_t)d->pitch ||
        (uint64_t)(d->height - 1) * (uint32_t)d->pitch +
            (uint64_t)d->width * 4 > d->capacity ||
        (uint64_t)d->address + d->capacity > UINT64_C(0x100000000) ||
        !d2r_mem_can_access(s->memory, d->address, d->capacity,
                            D2R_PROT_READ | D2R_PROT_WRITE)) return -1;
    s->result = d2r_cine_binding_copy(s->provider->binding, s->memory,
        s->object, d, s->x, s->y, s->height, s->flags) == D2R_CINE_COPY_OK ? 0 : -1;
    return s->result;
}
static int provider_copy(void *v, d2r_memory *m, uint32_t o, uint32_t address,
    int32_t pitch, uint32_t height, uint32_t x, uint32_t y, uint32_t flags) {
    d2r_cine_playback_provider *p = v;
    d2r_cine_session_metadata metadata;
    if (pitch <= 0 || (flags != 2 && flags != 0x10002) ||
        d2r_cine_binding_metadata(p->binding, m, o, &metadata)) return -1;
    copy_scope s = {p, m, o, address, height, x, y, flags, pitch, 0, -1};
    int rc = p->services.with_surface(p->services.context, m, address, pitch,
                                     copy_surface, &s);
    return rc == 0 && s.calls == 1 ? s.result : -1;
}
d2r_cine_playback_provider *d2r_cine_playback_provider_create(d2r_memory *m,
    uint32_t base, uint32_t slots, size_t max_bytes,
    const d2r_cine_playback_services *services) {
    if (!services || !services->monotonic_ns || !services->with_surface) return NULL;
    d2r_cine_playback_provider *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->binding = d2r_cine_binding_create_playback(m, base, slots, max_bytes);
    if (!p->binding) { free(p); return NULL; }
    p->services = *services;
    p->lifecycle = d2r_cine_binding_callbacks(p->binding);
    return p;
}
d2r_bink_playback d2r_cine_playback_provider_callbacks(d2r_cine_playback_provider *p) {
    if (!p) return (d2r_bink_playback){0};
    return (d2r_bink_playback){D2R_BINK_PLAYBACK_VERSION,
        {p, provider_open, provider_close}, provider_frame, provider_wait,
        provider_copy, provider_next};
}
int d2r_cine_playback_provider_destroy(d2r_cine_playback_provider *p) {
    if (!p) return 0;
    if (d2r_cine_binding_destroy(p->binding)) return -1;
    free(p);
    return 0;
}
