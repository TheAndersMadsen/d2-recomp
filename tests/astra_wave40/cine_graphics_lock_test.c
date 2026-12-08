/* Authored decoder/file boundary; real provider/binding/session/copy/owner. */
#include "cine_graphics_lock.h"
#include "cine.h"
#include "d2r/winshim.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static int identity, wrong_identity, fail_unmap;
static uint64_t now = 100;
static unsigned uses, opens, closes;
static const d2r_cine_surface_spec spec = {
    0x10000000, 77, 3, 3, 24,
    D2R_CINE_SURFACE_PACKED32, D2R_CINE_SURFACE_TOP_DOWN, 0
};
static const uint32_t record = 0x20000003;
static const d2r_cine_surface_provider_bridge *observed_bridge;
static unsigned publications;
static int fail_publication;
void *__real_d2r_mem_host_ptr(d2r_memory *, uint32_t, uint32_t);
void *__wrap_d2r_mem_host_ptr(d2r_memory *m, uint32_t a, uint32_t n)
{
    if (observed_bridge && a == record && n == 20) {
        assert(pthread_mutex_trylock(&gate) == EBUSY);
        assert(!observed_bridge->current_lock->owner);
        ++publications;
        if (fail_publication) { --fail_publication; return NULL; }
    }
    return __real_d2r_mem_host_ptr(m, a, n);
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n)
{
    if (fail_unmap && a == spec.base) { --fail_unmap; return -1; }
    return __real_d2r_mem_unmap(m, a, n);
}
static int clock_ns(void *v, uint64_t *out)
{
    assert(v == &now); *out = now; return 0;
}
static void unpinned(void)
{
    assert(!pthread_mutex_trylock(&gate)); assert(!pthread_mutex_unlock(&gate));
}
static void fill(d2r_memory *m, uint32_t a, size_t n)
{
    uint8_t *p = d2r_mem_host_ptr(m, a, (uint32_t)n); assert(p);
    memset(p, 0xa5, n);
}
static void unchanged(d2r_memory *m, uint32_t a, size_t n)
{
    uint8_t *p = d2r_mem_host_ptr(m, a, (uint32_t)n); assert(p);
    for (size_t i = 0; i < n; ++i) assert(p[i] == 0xa5);
}
static int use(void *v, const d2r_cine_copy_destination *d)
{
    assert(v == &uses); ++uses;
    assert(d->address == spec.base && d->capacity == spec.capacity);
    assert(d->width == 3 && d->height == 3 && d->pitch == 24);
    assert(pthread_mutex_trylock(&gate) == EBUSY);
    return -17; /* bridge returns admission independently of callback result */
}
static int scoped(d2r_cine_playback_services s, d2r_memory *m)
{
    return s.with_surface(s.context, m, spec.base, spec.pitch, use, &uses);
}
static void empty_token(d2r_cine_playback_services s)
{
    const d2r_cine_surface_provider_bridge *b = s.context;
    assert(!b->current_lock->owner && !b->current_lock->allocation &&
           !b->current_lock->lock);
}
static void rejected(d2r_cine_graphics *g, d2r_memory *m,
    d2r_cine_playback_services s, uint32_t address)
{
    assert(d2r_cine_graphics_lock_publish(g, &identity, address) == -1);
    empty_token(s); assert(scoped(s, m) == -1); unpinned();
    /* Rollback must leave the real owner ready for another acquisition. */
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(!d2r_cine_graphics_unlock(g, &identity));
}
struct thread_args { d2r_cine_graphics *g; d2r_memory *m; d2r_cine_playback_services s; };
static void *wrong_thread(void *v)
{
    struct thread_args *a = v;
    assert(scoped(a->s, a->m) == -1);
    assert(d2r_cine_graphics_unlock(a->g, &identity) == -1);
    empty_token(a->s);
    return NULL;
}

/* These two input boundaries are fixtures, not FFmpeg or a Windows file test. */
struct d2r_cine { unsigned frame; };
int d2r_file_copy_borrowed_tail(uint32_t handle, size_t limit,
    uint8_t **bytes, size_t *length)
{
    assert(handle == 7 && limit >= 5);
    *bytes = malloc(5); assert(*bytes); memcpy(*bytes, "MOVIE", 5);
    *length = 5; return 1;
}
int d2r_cine_open_memory(d2r_cine **out, const uint8_t *bytes, size_t length,
    char *error, size_t capacity)
{
    (void)error; (void)capacity;
    assert(length == 5 && !memcmp(bytes, "MOVIE", 5));
    *out = calloc(1, sizeof **out); assert(*out); ++opens; return 0;
}
void d2r_cine_close(d2r_cine *c) { if (c) { ++closes; free(c); } }
int d2r_cine_get_info(const d2r_cine *c, d2r_cine_info *out)
{
    assert(c); *out = (d2r_cine_info){.w = 2, .h = 1}; return 0;
}
int d2r_cine_get_bink_metadata(const d2r_cine *c, d2r_cine_bink_metadata *out)
{
    assert(c); *out = (d2r_cine_bink_metadata){7, 1, 0, 30, 1}; return 0;
}
const char *d2r_cine_errstr(const d2r_cine *c) { (void)c; return "fixture"; }
int d2r_cine_next(d2r_cine *c, int *kind, const uint8_t **rgba,
    double *pts, const int16_t **pcm, int *n)
{
    static const uint8_t pixels[] = {1, 37, 211, 255, 90, 12, 33, 77};
    *pts = 0; *pcm = NULL; *n = 0; *rgba = pixels;
    return *kind = c->frame++ ? D2R_CINE_EOF : D2R_CINE_VIDEO;
}

int main(void)
{
    d2r_memory *m = d2r_mem_reserve(); assert(m);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_mem_map(m, 0x20000000, 8192, D2R_PROT_READ | D2R_PROT_WRITE));
    assert(!pthread_mutex_unlock(&gate));
    d2r_cine_graphics *g = d2r_cine_graphics_create(m, &identity, &gate,
        &spec, &now, clock_ns); assert(g);
    assert(!d2r_cine_graphics_create(m, &identity, &gate, &spec, &now, clock_ns));
    d2r_cine_playback_services s = d2r_cine_graphics_services(g);
    const d2r_cine_surface_provider_bridge *bridge = s.context;
    observed_bridge = bridge;
    d2r_cine_surface_owner *owner = bridge->owner;
    assert(!d2r_cine_graphics_services(NULL).with_surface);
    fill(m, record-3, 32); fill(m, spec.base, 4096);
    assert(d2r_cine_graphics_lock_publish(g, &wrong_identity, record) == -1);
    empty_token(s); unchanged(m, record-3, 32);
    fail_publication = 1;
    assert(d2r_cine_graphics_lock_publish(g, &identity, record) == -1);
    empty_token(s); unchanged(m, record-3, 32); unpinned();
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(publications == 2);
    assert(d2r_load32(m, record+4, 0) == spec.base);
    assert(d2r_load32(m, record+8, 0) == (uint32_t)spec.pitch);
    unchanged(m, record-3, 7); unchanged(m, record+12, 17);
    unchanged(m, spec.base, 4096);
    assert(!scoped(s, m) && uses == 1); unpinned();
    d2r_cine_surface_lock stale = *bridge->current_lock;
    assert(d2r_cine_graphics_lock_publish(g, &identity, record+32) == -1);
    assert(bridge->current_lock->lock == stale.lock); /* preserve active lock */
    assert(!d2r_cine_graphics_unlock(g, &identity));
    empty_token(s); assert(scoped(s, m) == -1);
    assert(d2r_cine_graphics_unlock(g, &identity) == -1);
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    d2r_cine_surface_provider_bridge old = *bridge; old.current_lock = &stale;
    d2r_cine_playback_services old_services = d2r_cine_surface_provider_bridge_services(&old);
    assert(scoped(old_services, m) == -1);
    old.current_lock = bridge->current_lock; old.owner_context = &wrong_identity;
    assert(scoped(old_services, m) == -1);
    d2r_memory *other = d2r_mem_reserve(); assert(other);
    assert(scoped(s, other) == -1); assert(!d2r_mem_destroy(other));
    assert(!d2r_cine_graphics_unlock(g, &identity));

    /* All publication rejections preserve record/pixels and release token. */
    rejected(g, m, s, 0x30000000); rejected(g, m, s, UINT32_MAX-10);
    rejected(g, m, s, spec.base); rejected(g, m, s, spec.base+spec.capacity-1);
    unchanged(m, spec.base, 4096);
    uint32_t cross = 0x20000ff4; /* +4/+8 RW, but final eight bytes not RW */
    fill(m, cross, 20);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_mem_protect(m, 0x20001000, 4096, D2R_PROT_READ));
    assert(!pthread_mutex_unlock(&gate));
    rejected(g, m, s, cross); unchanged(m, cross, 20);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_mem_protect(m, 0x20001000, 4096, D2R_PROT_WRITE));
    assert(!pthread_mutex_unlock(&gate));
    rejected(g, m, s, 0x20001000);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_mem_protect(m, 0x20001000, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    assert(!pthread_mutex_unlock(&gate));
    unchanged(m, cross, 20);
    /* Exactly adjacent to logical capacity is legal; page extent isn't pixels. */
    assert(!d2r_cine_graphics_lock_publish(g, &identity, spec.base+spec.capacity));
    unchanged(m, spec.base, spec.capacity);
    assert(!d2r_cine_graphics_unlock(g, &identity));

    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    struct thread_args args = {g, m, s}; pthread_t thread;
    assert(!pthread_create(&thread, NULL, wrong_thread, &args));
    assert(!pthread_join(thread, NULL));
    assert(d2r_cine_graphics_lock_publish(g, &identity, record) == -1);
    assert(!d2r_cine_graphics_resize(g, &spec));
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(d2r_cine_graphics_unlock(g, &wrong_identity) == -1);
    empty_token(s); assert(!d2r_cine_graphics_resize(g, &spec));

    /* Actual provider consumes the stable token published by graphics. */
    assert(!pthread_mutex_lock(&gate));
    d2r_cine_playback_provider *p = d2r_cine_playback_provider_create(m,
        0x40000000, 2, 1024, &s); assert(p);
    d2r_bink_playback cb = d2r_cine_playback_provider_callbacks(p);
    uint32_t object = cb.lifecycle.open(cb.lifecycle.context, m, 7, 0x00800000);
    assert(object == 0x40000000);
    assert(!pthread_mutex_unlock(&gate));
    assert(!cb.do_frame(p, m, object));
    assert(cb.copy(p, m, object, spec.base, spec.pitch, 1, 1, 1, 2) == -1);
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    fill(m, spec.base, spec.capacity);
    assert(!cb.copy(p, m, object, d2r_load32(m, record+4, 0),
        (int32_t)d2r_load32(m, record+8, 0), UINT32_MAX, 1, 1, 2));
    const uint8_t expected[] = {211, 37, 1, 0, 33, 12, 90, 0};
    assert(!memcmp(d2r_mem_host_ptr(m, spec.base+28, 8), expected, 8));
    unchanged(m, spec.base, 28); unchanged(m, spec.base+36, spec.capacity-36);
    assert(cb.copy(p, m, object, spec.base, spec.pitch, 1, UINT32_MAX, 1, 2) == -1);
    unpinned(); stale = *bridge->current_lock;
    assert(!d2r_cine_graphics_release(g)); empty_token(s);
    assert(!d2r_mem_is_mapped(m, spec.base, 1));
    assert(cb.copy(p, m, object, spec.base, spec.pitch, 1, 1, 1, 2) == -1);
    d2r_cine_surface_spec resized = spec; resized.pitch = 28; resized.capacity = 89;
    assert(!d2r_cine_graphics_resize(g, &resized));
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(d2r_load32(m, record+8, 0) == 28);
    old = *bridge; old.current_lock = &stale;
    assert(scoped(old_services, m) == -1);
    assert(cb.copy(p, m, object, spec.base, spec.pitch, 1, 1, 1, 2) == -1);
    assert(!cb.copy(p, m, object, spec.base, 28, 1, 1, 1, 2));
    d2r_cine_surface_spec collision = spec; collision.base = 0x20000000;
    assert(d2r_cine_graphics_resize(g, &collision) == -1);
    empty_token(s); assert(!d2r_mem_is_mapped(m, spec.base, 1));
    assert(!d2r_cine_graphics_resize(g, &spec));
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    /* Administrative owner invalidation is revalidated by next provider use. */
    assert(!d2r_cine_surface_owner_protect(owner, D2R_PROT_READ));
    assert(cb.copy(p, m, object, spec.base, spec.pitch, 1, 1, 1, 2) == -1);
    assert(d2r_cine_graphics_unlock(g, &identity) == -1); empty_token(s);
    assert(!d2r_cine_graphics_resize(g, &spec));
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    fail_unmap = 1;
    assert(d2r_cine_graphics_resize(g, &resized) == -1); empty_token(s);
    assert(d2r_mem_is_mapped(m, spec.base, 1));
    assert(cb.copy(p, m, object, spec.base, spec.pitch, 1, 1, 1, 2) == -1);
    assert(!d2r_cine_graphics_resize(g, &spec));
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    fail_unmap = 1; assert(d2r_cine_graphics_close(g) == -1); empty_token(s);
    assert(d2r_cine_graphics_lock_publish(g, &identity, record) == -1);
    assert(d2r_cine_graphics_resize(g, &spec) == -1);
    assert(!d2r_cine_graphics_close(g));
    assert(cb.copy(p, m, object, spec.base, spec.pitch, 1, 1, 1, 2) == -1);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_cine_playback_provider_destroy(p));
    assert(!pthread_mutex_unlock(&gate));
    assert(opens == 1 && closes == 1);
    observed_bridge = NULL;
    assert(!d2r_cine_graphics_destroy(g));

    /* Arena teardown invalidates owner before even a stale arena is passed. */
    g = d2r_cine_graphics_create(m, &identity, &gate, &spec, &now, clock_ns);
    assert(g); s = d2r_cine_graphics_services(g);
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(!pthread_mutex_lock(&gate)); assert(!d2r_mem_destroy(m));
    assert(!pthread_mutex_unlock(&gate));
    assert(scoped(s, m) == -1);
    assert(d2r_cine_graphics_unlock(g, &identity) == -1);
    assert(d2r_cine_graphics_lock_publish(g, &identity, record) == -1);
    assert(!d2r_cine_graphics_destroy(g));
    assert(!pthread_mutex_destroy(&gate));
    puts("graphics lock: PASS publication/whole-record-RW/overlap/rollback/context/thread/stale/release/resize/close-retry/arena-teardown");
    puts("provider composition: PASS real provider/binding/session/copy/bridge/owner; authored file and decoder boundaries; no live playback claim");
    return 0;
}
