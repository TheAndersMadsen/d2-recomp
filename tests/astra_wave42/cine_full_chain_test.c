/* Authored source-only integration fixture. The tiny raw decoder below is a
 * test seam, NOT Bink/FFmpeg codec evidence. All downstream modules are real. */
#include "d2r/teb.h"
#define d2r_teb_current fixture_teb_current
#define d2r_teb_install fixture_teb_install
#define main audio_stub_fixture_main
#include "../claude_wave4/audio_stub_test.c"
#undef main
#undef d2r_teb_current
#undef d2r_teb_install
#include "cine.h"
#include "cine_graphics_lock.h"
#include "cine_packed_present.h"
#include "d2r/winshim.h"
#include "host_video.h"
#include <assert.h>
#include <errno.h>

/* Two distinct 3x2 RGBA frames, including nonopaque alpha. Expected RGB values
 * below are independent literals, not a second invocation of the decoder. */
static const uint8_t movie[] = {
    'R','A','W','2', 3,2,2,25,
    13,51,207,0, 42,51,200,77, 71,51,193,255,
    13,82,188,19, 42,82,181,128, 71,82,174,1,
    240,7,19,33, 6,222,81,0, 101,33,199,254,
    19,171,44,99, 90,12,33,77, 2,88,250,0
};
static const uint8_t expected_rgb[2][18] = {
    {13,51,207,42,51,200,71,51,193,13,82,188,42,82,181,71,82,174},
    {240,7,19,6,222,81,101,33,199,19,171,44,90,12,33,2,88,250}
};
struct d2r_cine { uint8_t frames[48]; unsigned next; };
static unsigned opens, closes, decodes;
int d2r_cine_open_memory(d2r_cine **out, const uint8_t *bytes, size_t n,
                         char *err, size_t cap)
{
    (void)err; (void)cap;
    *out = NULL;
    if (n != sizeof movie || memcmp(bytes, movie, 8)) return -1;
    d2r_cine *c = calloc(1, sizeof *c);
    if (!c) return -1;
    memcpy(c->frames, bytes + 8, sizeof c->frames);
    *out = c; ++opens; return 0;
}
void d2r_cine_close(d2r_cine *c) { if (c) { ++closes; free(c); } }
int d2r_cine_get_info(const d2r_cine *c, d2r_cine_info *out)
{
    assert(c); *out = (d2r_cine_info){0}; out->w = 3; out->h = 2;
    out->fps = 25; return 0;
}
int d2r_cine_get_bink_metadata(const d2r_cine *c, d2r_cine_bink_metadata *out)
{
    assert(c);
    *out = (d2r_cine_bink_metadata){
        .valid = D2R_CINE_BINK_EXACT_TOTAL_FRAMES |
                 D2R_CINE_BINK_HEADER_MODE_VERIFIED | D2R_CINE_BINK_EXACT_RATE,
        .total_frames = 2, .header_dimension_mode = 0,
        .rate_num = 25, .rate_den = 1};
    return 0; /* Authored metadata seam; no codec validation claim. */
}
const char *d2r_cine_errstr(const d2r_cine *c) { (void)c; return "raw fixture"; }
int d2r_cine_next(d2r_cine *c, int *kind, const uint8_t **rgba,
                   double *pts, const int16_t **pcm, int *n)
{
    *rgba = NULL; *pcm = NULL; *n = 0; *pts = c->next / 25.0;
    if (c->next == 2) return *kind = D2R_CINE_EOF;
    *rgba = c->frames + 24*c->next++; ++decodes;
    return *kind = D2R_CINE_VIDEO;
}
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static unsigned frame_index, uploads, presents, created, destroyed;
static d2r_video_backend backend;
static void unpinned(void)
{
    assert(!pthread_mutex_trylock(&gate));
    assert(!pthread_mutex_unlock(&gate));
}
static int create_surface(void *ctx, uint32_t w, uint32_t h)
{
    unpinned(); assert(w == 3 && h == 2); ++created;
    return backend.create_surface(ctx, w, h);
}
static void destroy_surface(void *ctx, int h)
{
    unpinned(); ++destroyed; backend.destroy_surface(ctx, h);
}
static void upload(void *ctx, int h, const uint32_t *p, uint32_t pitch,
                   const d2r_rect *r)
{
    unpinned(); assert(pitch == 3 && r->x == 0 && r->y == 0 && r->w == 3 && r->h == 2);
    for (unsigned i = 0; i < 6; ++i) {
        const uint8_t *rgb = expected_rgb[frame_index] + i*3;
        assert(d2r_rgba_r(p[i]) == rgb[0] && d2r_rgba_g(p[i]) == rgb[1]);
        assert(d2r_rgba_b(p[i]) == rgb[2] && d2r_rgba_a(p[i]) == 255);
    }
    ++uploads; backend.upload_indices(ctx, h, p, pitch, r);
}
static void present(void *ctx, int h)
{
    unpinned(); ++presents; backend.present(ctx, h);
}
static int clock_ns(void *ctx, uint64_t *out) { *out = *(uint64_t *)ctx; return 0; }
static uint32_t invoke(unsigned index, const uint32_t *args, unsigned n, uint32_t eax)
{
    int balanced = 0;
    d2r_reg_put(&g_c, D2R_REG_EAX, 4, eax);
    uint32_t result = call_import(index, args, n, &balanced);
    assert(balanced && !ntraps && !nmemtraps && !failures); return result;
}
static void readback(d2r_sdl_video *video, const char *dir, unsigned order)
{
    char path[4096];
    assert(snprintf(path, sizeof path, "%s/frame-%u-order-%u.ppm", dir,
                    frame_index+1, order) < (int)sizeof path);
    assert(d2r_sdl_video_save_screenshot(video, path));
    FILE *f = fopen(path, "rb"); assert(f);
    unsigned w, h, max;
    assert(fscanf(f, "P6\n%u %u\n%u", &w, &h, &max) == 3);
    assert(w == 3 && h == 2 && max == 255 && fgetc(f) == '\n');
    for (unsigned i = 0; i < 18; ++i) assert(fgetc(f) == expected_rgb[frame_index][i]);
    assert(fgetc(f) == EOF); assert(!fclose(f));
}
static const d2r_cine_surface_spec spec = {0x10000000, 41, 3, 2, 20,
    D2R_CINE_SURFACE_PACKED32, D2R_CINE_SURFACE_TOP_DOWN, 0};
static void seed(void)
{
    assert(!pthread_mutex_lock(&gate));
    memset(d2r_mem_host_ptr(g_mem, spec.base, 4096), 0xa5, 4096);
    assert(!pthread_mutex_unlock(&gate));
}
static void check_copy(unsigned order)
{
    assert(!pthread_mutex_lock(&gate));
    const uint8_t *pixels = d2r_mem_host_ptr(g_mem, spec.base, 4096); assert(pixels);
    for (unsigned i = 0; i < 4096; ++i) {
        unsigned y = i/20, x = i%20; uint8_t want = 0xa5;
        if (y < 2 && x < 12) {
            unsigned ch = x%4;
            want = ch == 3 ? 0 : expected_rgb[frame_index][(y*3+x/4)*3 +
                                                         (order ? ch : 2-ch)];
        }
        assert(pixels[i] == want);
    }
    assert(!pthread_mutex_unlock(&gate));
}
static int pinned_use(void *ctx, const d2r_cine_copy_destination *d)
{
    unsigned *count = ctx; ++*count;
    assert(d->capacity == 41 && d->width == 3 && d->height == 2 && d->pitch == 20);
    assert(pthread_mutex_trylock(&gate) == EBUSY); return 0;
}
int main(int argc, char **argv)
{
    assert(argc == 2); /* caller supplies a fresh ignored run directory */
    char path[4096];
    assert(snprintf(path, sizeof path, "%s/movie.raw2", argv[1]) < (int)sizeof path);
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite(movie, 1, sizeof movie, f) == sizeof movie); assert(!fclose(f));
    d2r_file_set_root(argv[1]); d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve(); assert(g_mem);
    d2r_pe_image *img = NULL;
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_pe_load(g_mem, pe, build_pe(), 0, &img));
    d2r_dispatch_init(g_mem, targets, 1);
    assert(!d2r_dispatch_add_image(img)); d2r_dispatch_set_contracts(k_real, NK_REAL);
    assert(!d2r_thread_setup_main(&g_c, g_mem));
    const uint32_t record = 0x20000000;
    assert(!d2r_mem_map(g_mem, record, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    memset(d2r_mem_host_ptr(g_mem, record, 20), 0x6b, 20);
    assert(!pthread_mutex_unlock(&gate));
    d2r_cpu_set_trap(count_trap, NULL); assert(!d2r_register_audio_stubs());
    uint64_t now = 100; int identity = 0;
    d2r_cine_graphics *g = d2r_cine_graphics_create(g_mem, &identity, &gate,
                                                   &spec, &now, clock_ns); assert(g);
    d2r_cine_playback_services services = d2r_cine_graphics_services(g);
    assert(!pthread_mutex_lock(&gate));
    d2r_cine_playback_provider *provider = d2r_cine_playback_provider_create(
        g_mem, 0x40000000, 2, D2R_CINE_COPY_LIMIT, &services); assert(provider);
    assert(!pthread_mutex_unlock(&gate));
    d2r_bink_playback cb = d2r_cine_playback_provider_callbacks(provider);
    uint32_t file = d2r_CreateFileA("movie.raw2", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    assert(file != D2R_INVALID_HANDLE);
    uint32_t args[] = {file, 0x00800000};
    assert(invoke(9, args, 2, 55) == 0 && opens == 0); /* Explicit opt-in. */
    assert(!d2r_audio_set_bink_playback(&cb));
    assert(!pthread_mutex_lock(&gate));
    uint32_t obj = invoke(9, args, 2, 55);
    assert(!pthread_mutex_unlock(&gate));
    assert(obj == 0x40000000 && opens == 1 && decodes == 0);
    assert(d2r_CloseHandle(file)); args[0] = obj;
    assert(d2r_load32(g_mem, obj, 0) == 3 && d2r_load32(g_mem, obj+4, 0) == 2);
    assert(d2r_load32(g_mem, obj+8, 0) == 2);
    char err[256];
    d2r_sdl_video *video = d2r_sdl_video_create("cine full chain", 3, 2, 3, 2, err, sizeof err);
    if (!video) { fprintf(stderr, "%s\n", err); return 1; }
    assert(d2r_sdl_video_init_renderer(video, 0, err, sizeof err));
    backend = *d2r_sdl_video_backend(video);
    d2r_video_backend checked = backend;
    checked.create_surface = create_surface; checked.destroy_surface = destroy_surface;
    checked.upload_indices = upload; checked.present = present;
    d2r_cine_packed_present *presenter = d2r_cine_packed_present_create(&checked, D2R_CINE_PRESENT_MODE_A);
    assert(presenter && !d2r_cine_packed_present_resize(presenter, 3, 2));
    uint32_t copy[] = {obj, spec.base, 20, UINT32_MAX, 0, 0, 2};
    assert(invoke(7, args, 1, 55) == 0 && decodes == 1);
    seed();
    assert(cb.copy(provider, g_mem, obj, spec.base, 20, 2, 0, 0, 2) == -1);
    assert(d2r_cine_packed_present_draw(presenter, &services, g_mem, spec.base, 20, 1) == -1);
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(d2r_load32(g_mem, record+4, 0) == spec.base && d2r_load32(g_mem, record+8, 0) == 20);
    assert(d2r_load32(g_mem, record, 0) == 0x6b6b6b6b &&
           d2r_load32(g_mem, record+12, 0) == 0x6b6b6b6b &&
           d2r_load32(g_mem, record+16, 0) == 0x6b6b6b6b);
    copy[1] = d2r_load32(g_mem, record+4, 0); copy[2] = d2r_load32(g_mem, record+8, 0);
    /* Snapshot only; never modify graphics' borrowed internal token/bridge. */
    d2r_cine_surface_provider_bridge stale_bridge = *(d2r_cine_surface_provider_bridge *)services.context;
    d2r_cine_surface_lock stale_token = *stale_bridge.current_lock;
    stale_bridge.current_lock = &stale_token;
    d2r_cine_playback_services stale = d2r_cine_surface_provider_bridge_services(&stale_bridge);
    unsigned uses = 0;
    assert(!services.with_surface(services.context, g_mem, spec.base, 20, pinned_use, &uses));
    assert(uses == 1); unpinned();
    for (frame_index = 0; frame_index < 2; ++frame_index) {
        if (frame_index) {
            assert(invoke(12, args, 1, 55) == 1); /* second frame isn't due */
            now += 40000000;
        }
        assert(invoke(12, args, 1, 55) == 0);
        assert(invoke(7, args, 1, 55) == 0);
        assert(invoke(7, args, 1, 55) == 0 && decodes == frame_index+1);
        for (unsigned order = 0; order < 2; ++order) {
            seed(); copy[6] = 2 | (order << 16);
            assert(invoke(5, copy, 7, 55) == 1); check_copy(order); unpinned();
            assert(!d2r_cine_packed_present_draw(presenter, &services, g_mem,
                                                 copy[1], (int32_t)copy[2], order+1));
            check_copy(order); readback(video, argv[1], order);
        }
        assert(invoke(8, args, 1, 123) == 123);
    }
    frame_index = 1;
    assert(uploads == 4 && presents == 4 && decodes == 2);
    assert(!d2r_cine_graphics_unlock(g, &identity));
    assert(cb.copy(provider, g_mem, obj, spec.base, 20, 2, 0, 0, 2) == -1);
    assert(d2r_cine_packed_present_draw(presenter, &services, g_mem, spec.base, 20, 2) == -1);
    check_copy(1); /* failed operations preserve all pixels and guard bytes */
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(stale.with_surface(stale.context, g_mem, spec.base, 20, pinned_use, &uses) == -1);
    assert(uses == 1);
    assert(d2r_cine_packed_present_draw(presenter, &stale, g_mem, spec.base, 20, 2) == -1);
    assert(uploads == 4 && presents == 4); check_copy(1); unpinned();
    assert(!d2r_cine_packed_present_draw(presenter, &services, g_mem, spec.base, 20, 2));
    assert(!d2r_cine_graphics_resize(g, &spec)); /* identical address, new generation */
    assert(!d2r_cine_graphics_lock_publish(g, &identity, record));
    assert(d2r_cine_packed_present_draw(presenter, &stale, g_mem, spec.base, 20, 2) == -1);
    seed(); assert(invoke(5, copy, 7, 55) == 1); check_copy(1);
    assert(!d2r_cine_packed_present_draw(presenter, &services, g_mem, spec.base, 20, 2));
    assert(!d2r_cine_graphics_close(g));
    assert(!d2r_mem_is_mapped(g_mem, spec.base, 1));
    assert(cb.copy(provider, g_mem, obj, spec.base, 20, 2, 0, 0, 2) == -1);
    assert(d2r_cine_packed_present_draw(presenter, &services, g_mem, spec.base, 20, 2) == -1);
    assert(uploads == 6 && presents == 6); unpinned();
    assert(!d2r_audio_set_bink_playback(NULL));
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_cine_playback_provider_destroy(provider)); /* open movie cleanup */
    assert(!pthread_mutex_unlock(&gate));
    assert(opens == 1 && closes == 1 && decodes == 2);
    assert(!d2r_mem_is_mapped(g_mem, obj, 1));
    d2r_cine_packed_present_destroy(presenter);
    assert(created == 1 && destroyed == 1);
    d2r_sdl_video_destroy(video); assert(!d2r_cine_graphics_destroy(g));
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); memset(&g_c, 0, sizeof g_c);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_pe_destroy(img)); assert(!d2r_mem_destroy(g_mem)); g_mem = NULL;
    assert(!pthread_mutex_unlock(&gate)); assert(!pthread_mutex_destroy(&gate));
    assert(!ntraps && !nmemtraps && !failures);
    puts("PASS authored full chain: IAT/binding/provider/decoder-bridge/session/copy/graphics/owner/packed/SDL");
    puts("PASS exact 3x2 RGB: 2 frames x 2 orders; opaque upload; 4096-byte guards; rational wait; decode cache");
    puts("PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/presents; decoder/surface/arena cleanup");
    return 0;
}
