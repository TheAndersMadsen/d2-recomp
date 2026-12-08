#include "cine_surface_owner.h"
#include <assert.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static const d2r_cine_surface_spec spec = {
    0x20000, 5000, 3, 2, 16, D2R_CINE_SURFACE_PACKED32,
    D2R_CINE_SURFACE_TOP_DOWN, 0
};
static int calls;
/* Linker fault injection at the real unmap boundary; subsequent calls use
 * address_space.c. No fabricated allocation or concurrency implementation. */
static int fail_unmap;
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t base, uint32_t capacity)
{
    if (fail_unmap) { fail_unmap = 0; return -1; }
    return __real_d2r_mem_unmap(m, base, capacity);
}
static int copy_pixels(void *user, d2r_memory *m,
                       const d2r_cine_copy_destination *d)
{
    (void)user;
    const uint8_t pixels[4] = {11, 22, 33, 44};
    const d2r_cine_copy_frame frame = {pixels, 4, 1, 1, 4,
                                      D2R_CINE_COPY_RGBA8, 0};
    ++calls;
    assert(d->capacity == 5000 && d->height == 2 && d->width == 3);
    assert(d2r_cine_frame_copy(m, &frame, d, 2, 1, 999, 2, 0) == D2R_CINE_COPY_OK);
    assert(d2r_load8(m, spec.base + 24, 0) == 33);
    assert(d2r_cine_frame_copy(m, &frame, d, 3, 1, 999, 2, 0) == D2R_CINE_COPY_BOUNDS);
    return -73;
}

static void reject(d2r_cine_surface_owner *o, const void *ctx,
    d2r_cine_surface_lock t, d2r_memory *m, uint32_t address, int32_t pitch)
{
    int result = 123, before = calls;
    assert(d2r_cine_surface_owner_with_locked_destination(o, ctx, t, m,
        address, pitch, copy_pixels, NULL, &result) == -1);
    assert(result == 123 && calls == before);
}

typedef struct wrong_thread_args {
    d2r_cine_surface_owner *owner;
    const void *context;
    d2r_cine_surface_lock token;
    d2r_memory *memory;
} wrong_thread_args;
static void *wrong_thread(void *user)
{
    wrong_thread_args *a = user;
    reject(a->owner, a->context, a->token, a->memory, spec.base, spec.pitch);
    assert(d2r_cine_surface_owner_unlock(a->owner, a->context, a->token) == -1);
    return NULL;
}

static void lifecycle(void)
{
    pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
    int ctx = 0, other = 0;
    d2r_memory *m = d2r_mem_reserve(), *wrong = d2r_mem_reserve();
    d2r_memory *flat = d2r_mem_create_flat(65536);
    assert(m && wrong && flat);
    assert(!d2r_cine_surface_owner_create(flat, &ctx, &gate));
    assert(!d2r_cine_surface_owner_create(m, NULL, &gate));
    d2r_cine_surface_owner *o = d2r_cine_surface_owner_create(m, &ctx, &gate);
    assert(o);
    d2r_cine_surface_lock t = {0}, old;
    assert(d2r_cine_surface_owner_lock(o, &ctx, &t) == -1);
    assert(!t.owner);
    for (unsigned i = 0; i < 12; ++i) {
        d2r_cine_surface_spec bad = spec;
        switch (i) {
        case 0: bad.base = 0; break;
        case 1: bad.base++; break;
        case 2: bad.capacity = 0; break;
        case 3: bad.capacity = D2R_CINE_COPY_LIMIT + 1; break;
        case 4: bad.width = UINT32_MAX; break;
        case 5: bad.height = UINT32_MAX; break;
        case 6: bad.pitch = -16; break;
        case 7: bad.capacity = 31; break;
        case 8: bad.format++; break;
        case 9: bad.orientation++; break;
        case 10: bad.dimension_mode = 1; break;
        default: bad.base = 0xfffff000; break;
        }
        assert(d2r_cine_surface_owner_allocate(o, &bad) == -1);
    }
    assert(d2r_mem_map(m, spec.base, spec.capacity, 3) == 0);
    assert(d2r_cine_surface_owner_allocate(o, &spec) == -1);
    assert(d2r_mem_unmap(m, spec.base, spec.capacity) == 0);
    assert(d2r_cine_surface_owner_allocate(o, &spec) == 0);
    assert(d2r_cine_surface_owner_allocate(o, &spec) == -1);
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    assert(d2r_cine_surface_owner_lock(o, &other, &t) == -1);
    assert(d2r_cine_surface_owner_lock(o, &ctx, &t) == 0);
    old = t;
    wrong_thread_args args = {o, &ctx, t, m};
    pthread_t foreign;
    assert(pthread_create(&foreign, NULL, wrong_thread, &args) == 0);
    assert(pthread_join(foreign, NULL) == 0);
    t.owner = NULL;
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    t = old;
    int untouched = 18;
    assert(d2r_cine_surface_owner_with_locked_destination(o, &ctx, t, m,
        spec.base, spec.pitch, NULL, NULL, &untouched) == -1);
    assert(untouched == 18);
    assert(d2r_cine_surface_owner_with_locked_destination(o, &ctx, t, m,
        spec.base, spec.pitch, copy_pixels, NULL, NULL) == -1);
    assert(d2r_cine_surface_owner_lock(o, &ctx, &t) == -1);
    reject(o, &other, t, m, spec.base, spec.pitch);
    reject(o, &ctx, t, wrong, spec.base, spec.pitch);
    reject(o, &ctx, t, m, spec.base + 4, spec.pitch);
    reject(o, &ctx, t, m, spec.base, -16);
    reject(o, &ctx, t, m, spec.base, 12);
    t.allocation++;
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    t = old;
    t.lock++;
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    t = old;
    /* RW check covers owner capacity beyond visible rows, not just copy span. */
    pthread_mutex_lock(&gate);
    assert(d2r_mem_protect(m, spec.base + 4096, 904, D2R_PROT_READ) == 0);
    pthread_mutex_unlock(&gate);
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    pthread_mutex_lock(&gate);
    assert(d2r_mem_protect(m, spec.base + 4096, 904, 3) == 0);
    pthread_mutex_unlock(&gate);
    int result = 0;
    assert(d2r_cine_surface_owner_with_locked_destination(o, &ctx, t, m,
        spec.base, spec.pitch, copy_pixels, NULL, &result) == 0);
    assert(result == -73);
    assert(d2r_cine_surface_owner_unlock(o, &other, t) == -1);
    assert(d2r_cine_surface_owner_unlock(o, &ctx, t) == 0);
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    assert(d2r_cine_surface_owner_lock(o, &ctx, &t) == 0);
    reject(o, &ctx, old, m, spec.base, spec.pitch);
    assert(d2r_cine_surface_owner_protect(o, D2R_PROT_READ) == 0);
    assert(d2r_cine_surface_owner_lock(o, &ctx, &t) == -1);
    assert(d2r_cine_surface_owner_protect(o, 3) == 0);
    assert(d2r_cine_surface_owner_lock(o, &ctx, &t) == 0);
    old = t;
    assert(d2r_cine_surface_owner_release(o) == 0);
    assert(!d2r_mem_is_mapped(m, spec.base, spec.capacity));
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    assert(d2r_cine_surface_owner_allocate(o, &spec) == 0);
    assert(d2r_cine_surface_owner_lock(o, &ctx, &t) == 0);
    assert(t.allocation != old.allocation);
    reject(o, &ctx, old, m, spec.base, spec.pitch);
    fail_unmap = 1;
    assert(d2r_cine_surface_owner_close(o) == -1);
    assert(d2r_mem_is_mapped(m, spec.base, spec.capacity));
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    assert(d2r_cine_surface_owner_allocate(o, &spec) == -1);
    assert(d2r_cine_surface_owner_close(o) == 0);
    reject(o, &ctx, t, m, spec.base, spec.pitch);
    assert(d2r_cine_surface_owner_allocate(o, &spec) == -1);
    assert(d2r_cine_surface_owner_destroy(o) == 0);
    assert(d2r_mem_destroy(m) == 0);
    assert(d2r_mem_destroy(wrong) == 0);
    assert(d2r_mem_destroy(flat) == 0);
    pthread_mutex_destroy(&gate);
    puts("surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy");
}

typedef struct concurrent {
    pthread_mutex_t gate, sync;
    pthread_cond_t cond;
    d2r_memory *memory;
    d2r_cine_surface_owner *owner;
    d2r_cine_surface_lock token;
    int entered, attempted, operation;
    atomic_int done;
} concurrent;

static int pinned(void *user, d2r_memory *m, const d2r_cine_copy_destination *d)
{
    concurrent *c = user;
    pthread_mutex_lock(&c->sync);
    c->entered = 1;
    pthread_cond_broadcast(&c->cond);
    while (!c->attempted) pthread_cond_wait(&c->cond, &c->sync);
    pthread_mutex_unlock(&c->sync);
    assert(!atomic_load(&c->done));
    assert(d2r_mem_can_access(m, d->address, d->capacity, 3));
    d2r_store8(m, d->address + d->capacity - 1, 0xa5, 0);
    return 91;
}
static void *use_thread(void *user)
{
    concurrent *c = user;
    assert(d2r_cine_surface_owner_lock(c->owner, c, &c->token) == 0);
    int result = 0;
    assert(d2r_cine_surface_owner_with_locked_destination(c->owner, c,
        c->token, c->memory, spec.base, spec.pitch, pinned, c, &result) == 0);
    assert(result == 91);
    return NULL;
}
static void *invalidate_thread(void *user)
{
    concurrent *c = user;
    pthread_mutex_lock(&c->sync);
    while (!c->entered) pthread_cond_wait(&c->cond, &c->sync);
    /* Deterministic evidence the pin gate is held, without timed sleeps. */
    assert(pthread_mutex_trylock(&c->gate) == EBUSY);
    c->attempted = 1;
    pthread_cond_broadcast(&c->cond);
    pthread_mutex_unlock(&c->sync);
    switch (c->operation) {
    case 0: assert(d2r_cine_surface_owner_release(c->owner) == 0); break;
    case 1: assert(d2r_cine_surface_owner_protect(c->owner, D2R_PROT_READ) == 0); break;
    case 2: assert(d2r_cine_surface_owner_close(c->owner) == 0); break;
    default:
        pthread_mutex_lock(&c->gate);
        assert(d2r_mem_destroy(c->memory) == 0);
        pthread_mutex_unlock(&c->gate);
        break;
    }
    atomic_store(&c->done, 1);
    return NULL;
}
static void concurrency(void)
{
    for (int operation = 0; operation < 4; ++operation) {
        concurrent c = {0};
        c.operation = operation;
        atomic_init(&c.done, 0);
        assert(pthread_mutex_init(&c.gate, NULL) == 0);
        assert(pthread_mutex_init(&c.sync, NULL) == 0);
        assert(pthread_cond_init(&c.cond, NULL) == 0);
        c.memory = d2r_mem_reserve();
        assert(c.memory);
        c.owner = d2r_cine_surface_owner_create(c.memory, &c, &c.gate);
        assert(c.owner && d2r_cine_surface_owner_allocate(c.owner, &spec) == 0);
        pthread_t reader, writer;
        assert(pthread_create(&reader, NULL, use_thread, &c) == 0);
        assert(pthread_create(&writer, NULL, invalidate_thread, &c) == 0);
        assert(pthread_join(reader, NULL) == 0);
        assert(pthread_join(writer, NULL) == 0);
        assert(atomic_load(&c.done));
        /* NULL after destruction: no dereference of a freed arena handle. */
        if (operation == 3) c.memory = NULL;
        reject(c.owner, &c, c.token, c.memory, spec.base, spec.pitch);
        assert(d2r_cine_surface_owner_destroy(c.owner) == 0);
        assert(d2r_mem_destroy(c.memory) == 0);
        pthread_cond_destroy(&c.cond);
        pthread_mutex_destroy(&c.sync);
        pthread_mutex_destroy(&c.gate);
    }
    puts("surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin");
}
int main(void)
{
    lifecycle();
    concurrency();
    puts("surface owner: standalone opt-in proof only; no Glide integration or playback activation");
    return 0;
}
