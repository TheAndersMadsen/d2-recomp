/* Authored pixels; real graphics/owner/arena and real Mode A mock backend. */
#include "cine_packed_present.h"
#include "cine_graphics_lock.h"
#ifdef TEST_SDL
#include "host_video.h"
#endif
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static int identity, copying, fail_create, release_on_upload;
static d2r_cine_graphics *graphics;
static d2r_video_backend real_backend;
static unsigned uploads;
static uint32_t expected[12], width, height;
static const uint32_t base = 0x10000000, record = 0x20000000;
void *__real_d2r_mem_host_ptr(d2r_memory *, uint32_t, uint32_t);
void *__wrap_d2r_mem_host_ptr(d2r_memory *m, uint32_t a, uint32_t n)
{
    if (copying) assert(pthread_mutex_trylock(&gate) == EBUSY);
    return __real_d2r_mem_host_ptr(m, a, n);
}
static void unpinned(void)
{
    assert(!pthread_mutex_trylock(&gate));
    assert(!pthread_mutex_unlock(&gate));
}
static int create(void *ctx, uint32_t w, uint32_t h)
{
    unpinned();
    return fail_create ? 0 : real_backend.create_surface(ctx, w, h);
}
static void destroy(void *ctx, int handle)
{
    unpinned(); real_backend.destroy_surface(ctx, handle);
}
static void upload(void *ctx, int handle, const uint32_t *pixels,
    uint32_t pitch, const d2r_rect *r)
{
    unpinned();
    assert(pitch == width && r->x == 0 && r->y == 0);
    assert(r->w == width && r->h == height);
    if (release_on_upload) {
        /* Destroy source mapping before inspecting/uploading the host copy. */
        assert(!d2r_cine_graphics_release(graphics));
        release_on_upload = 0;
    }
    assert(!memcmp(pixels, expected, width * height * sizeof *pixels));
    ++uploads;
    real_backend.upload_indices(ctx, handle, pixels, pitch, r);
}
static void present(void *ctx, int handle)
{
    unpinned(); real_backend.present(ctx, handle);
}
static int clock_ns(void *v, uint64_t *out)
{
    (void)v; *out = 0; return 0;
}
static int draw(d2r_cine_packed_present *p, d2r_cine_playback_services *s,
    d2r_memory *m, int32_t pitch, uint32_t order)
{
    copying = 1;
    int rc = d2r_cine_packed_present_draw(p, s, m, base, pitch, order);
    copying = 0;
    unpinned(); return rc;
}
static void seed(d2r_memory *m, const d2r_cine_surface_spec *s, uint32_t order)
{
    assert(!pthread_mutex_lock(&gate));
    uint8_t *p = d2r_mem_host_ptr(m, base, 4096); assert(p);
    memset(p, 0xa5, 4096);
    width = s->width; height = s->height;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            uint8_t r = (uint8_t)(13 + 29*x), g = (uint8_t)(51 + 31*y);
            uint8_t b = (uint8_t)(207 - 7*x - 19*y);
            uint8_t *c = p + y*s->pitch + 4*x;
            c[0] = order == D2R_CINE_PRESENT_BGR0 ? b : r;
            c[1] = g; c[2] = order == D2R_CINE_PRESENT_BGR0 ? r : b;
            c[3] = 0; /* opaque output must not inherit this zero */
            expected[y*width+x] = d2r_rgba_pack(r, g, b, 255);
        }
    }
    assert(!pthread_mutex_unlock(&gate));
}
static d2r_cine_copy_destination bad;
static int malformed(void *ctx, d2r_memory *m, uint32_t a, int32_t pitch,
    d2r_cine_surface_use use, void *user)
{
    (void)ctx; (void)m; (void)a; (void)pitch;
    assert(!pthread_mutex_lock(&gate));
    (void)use(user, &bad); /* bridge admission deliberately ignores result */
    assert(!pthread_mutex_unlock(&gate)); return 0;
}
struct thread_args { d2r_cine_packed_present *p; d2r_cine_playback_services *s;
                     d2r_memory *m; int32_t pitch; };
static void *wrong_thread(void *v)
{
    struct thread_args *a = v;
    assert(draw(a->p, a->s, a->m, a->pitch, D2R_CINE_PRESENT_BGR0) == -1);
    return NULL;
}
int main(int argc, char **argv)
{
#ifndef TEST_SDL
    (void)argc; (void)argv;
    d2r_mock_video mock;
    real_backend = *d2r_video_mock(&mock);
#else
    assert(argc == 2);
    char err[256];
    d2r_sdl_video *video = d2r_sdl_video_create("packed test", 3, 2, 3, 2,
                                              err, sizeof err);
    if (!video) { fprintf(stderr, "%s\n", err); return 1; }
    assert(d2r_sdl_video_init_renderer(video, 0, err, sizeof err));
    real_backend = *d2r_sdl_video_backend(video);
#endif
    d2r_video_backend backend = real_backend;
    backend.create_surface = create; backend.destroy_surface = destroy;
    backend.upload_indices = upload; backend.present = present;
    assert(!d2r_cine_packed_present_create(&backend, 0));
    assert(!d2r_cine_packed_present_create(&backend, 2));
    assert(!d2r_cine_packed_present_create(NULL, 1));
    d2r_video_backend missing = backend; missing.upload_indices = NULL;
    assert(!d2r_cine_packed_present_create(&missing, 1));
    d2r_cine_packed_present *p = d2r_cine_packed_present_create(&backend, 1);
    assert(p);
    d2r_memory *m = d2r_mem_reserve(); assert(m);
    assert(!d2r_mem_map(m, record, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    d2r_cine_surface_spec spec = {base, 41, 3, 2, 20,
        D2R_CINE_SURFACE_PACKED32, D2R_CINE_SURFACE_TOP_DOWN, 0};
    graphics = d2r_cine_graphics_create(m, &identity, &gate, &spec, NULL, clock_ns);
    assert(graphics);
    d2r_cine_playback_services s = d2r_cine_graphics_services(graphics);
    assert(draw(p, &s, m, 20, 1) == -1);
    assert(!d2r_cine_packed_present_resize(p, 3, 2));
    assert(draw(p, &s, m, 20, 1) == -1); /* unlocked */
    assert(!d2r_cine_graphics_lock_publish(graphics, &identity, record));
    seed(m, &spec, 1);
    uint8_t before[4096]; memcpy(before, d2r_mem_host_ptr(m, base, 4096), 4096);
    assert(!draw(p, &s, m, 20, 1));
    assert(!memcmp(before, d2r_mem_host_ptr(m, base, 4096), 4096));
#ifdef TEST_SDL
    assert(d2r_sdl_video_save_screenshot(video, argv[1]));
    FILE *f = fopen(argv[1], "rb"); assert(f);
    unsigned w, h, max;
    assert(fscanf(f, "P6\n%u %u\n%u", &w, &h, &max) == 3);
    assert(w == 3 && h == 2 && max == 255 && fgetc(f) == '\n');
    for (unsigned i = 0; i < 6; ++i) {
        assert(fgetc(f) == d2r_rgba_r(expected[i]));
        assert(fgetc(f) == d2r_rgba_g(expected[i]));
        assert(fgetc(f) == d2r_rgba_b(expected[i]));
    }
    assert(fgetc(f) == EOF); assert(!fclose(f));
#endif
    seed(m, &spec, 2); assert(!draw(p, &s, m, 20, 2));
    unsigned count = uploads;
    assert(draw(p, &s, m, 20, 3) == -1);
    assert(draw(p, &s, m, 16, 1) == -1);
    assert(d2r_cine_packed_present_draw(p, &s, m, base+4, 20, 1) == -1);
    struct thread_args args = {p, &s, m, 20}; pthread_t thread;
    assert(!pthread_create(&thread, NULL, wrong_thread, &args));
    assert(!pthread_join(thread, NULL));
    d2r_cine_playback_services malformed_services = {NULL, NULL, malformed};
    bad = (d2r_cine_copy_destination){base, 39, 3, 2, 20};
    assert(draw(p, &malformed_services, m, 20, 1) == -1);
    bad.capacity = 41; bad.pitch = 8;
    assert(draw(p, &malformed_services, m, 8, 1) == -1);
    bad.pitch = -20;
    assert(draw(p, &malformed_services, m, -20, 1) == -1);
    bad.pitch = 20; bad.width = 4;
    assert(draw(p, &malformed_services, m, 20, 1) == -1);
    assert(uploads == count);
    assert(d2r_cine_packed_present_resize(p, UINT32_MAX, UINT32_MAX) == -1);
    assert(d2r_cine_packed_present_resize(p, 0, 2) == -1);
    assert(!draw(p, &s, m, 20, 2)); /* invalid resize preserved state */
    fail_create = 1;
    assert(d2r_cine_packed_present_resize(p, 2, 3) == -1);
    assert(draw(p, &s, m, 20, 2) == -1); fail_create = 0;
    assert(!d2r_cine_packed_present_resize(p, 2, 3));
    assert(draw(p, &s, m, 20, 2) == -1); /* old owner geometry */
    spec.width = 2; spec.height = 3; spec.pitch = 12; spec.capacity = 37;
    assert(!d2r_cine_graphics_resize(graphics, &spec));
    assert(draw(p, &s, m, 12, 1) == -1);
    assert(!d2r_cine_graphics_lock_publish(graphics, &identity, record));
    seed(m, &spec, 1); release_on_upload = 1;
    assert(!draw(p, &s, m, 12, 1));
    assert(!d2r_mem_is_mapped(m, base, 1));
    assert(draw(p, &s, m, 12, 1) == -1);
    assert(!d2r_cine_graphics_resize(graphics, &spec));
    assert(!d2r_cine_graphics_lock_publish(graphics, &identity, record));
    assert(!pthread_mutex_lock(&gate)); assert(!d2r_mem_destroy(m));
    assert(!pthread_mutex_unlock(&gate));
    assert(draw(p, &s, m, 12, 1) == -1); /* owner rejects stale arena */
    assert(!d2r_cine_graphics_destroy(graphics));
    d2r_cine_packed_present_destroy(p);
    d2r_cine_packed_present_destroy(NULL);
#ifndef TEST_SDL
    assert(mock.surfaces_created == 2 && mock.surfaces_destroyed == 2);
    assert(mock.presents == uploads && mock.upload_count == uploads);
    assert(mock.palette_sets == 0 && !mock.has_surface);
    puts("PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown");
#else
    d2r_sdl_video_destroy(video);
    puts("PASS SDL dummy: exact 3x2 RGB readback plus adapter lifecycle checks");
#endif
    assert(!pthread_mutex_destroy(&gate));
    return 0;
}
