#include "game_session.h"
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef D2R_SESSION_TEST_GDI
#include "gdi_host_bridge.h"
#endif
#ifdef D2R_SESSION_TEST_SDL
#include "host_video.h"
#endif

struct sink {
    pthread_t owner;
    int created, destroyed, presents, fail, uniform;
    uint32_t w, h, pixels[64];
    d2r_palette palette;
};
static void main_only(struct sink *k) { assert(pthread_equal(k->owner, pthread_self())); }
static int create(void *ctx, uint32_t w, uint32_t h) {
    struct sink *k = ctx; main_only(k);
    if (k->fail) return 0;
    assert(w * h <= 64); k->w = w; k->h = h;
    return ++k->created;
}
static void destroy(void *ctx, int handle) {
    struct sink *k = ctx; main_only(k); assert(handle > 0); ++k->destroyed;
}
static void palette(void *ctx, const d2r_palette *p) {
    struct sink *k = ctx; main_only(k); k->palette = *p;
}
static void upload(void *ctx, int handle, const uint32_t *p, uint32_t pitch,
                   const d2r_rect *r) {
    struct sink *k = ctx; main_only(k); assert(handle > 0);
    assert(!r->x && !r->y && r->w == k->w && r->h == k->h && pitch == k->w);
    memcpy(k->pixels, p, (size_t)k->w * k->h * sizeof *p);
    if (k->uniform) {
        for (uint32_t i = 0; i < k->w * k->h; ++i) assert(p[i] == k->palette.c[0]);
    }
}
static void present(void *ctx, int handle) {
    struct sink *k = ctx; main_only(k); assert(handle > 0); ++k->presents;
}
static d2r_video_backend backend(struct sink *k) {
    k->owner = pthread_self();
    return (d2r_video_backend){"test", k, create, destroy, palette, upload, present};
}
static void submit(d2r_video_backend *b, int h, uint32_t value) {
    uint32_t p[4] = {value, value, value, value};
    d2r_palette pal = {{0}}; pal.c[0] = value;
    d2r_rect r = {0, 0, 2, 2};
    b->set_palette(b->ctx, &pal);
    b->upload_indices(b->ctx, h, p, 2, &r);
    b->present(b->ctx, h);
    memset(p, 0, sizeof p); /* caller storage no longer belongs to session */
}
static void basic(void) {
    struct sink k = {0}; d2r_video_backend dst = backend(&k);
    assert(!d2r_game_session_create(NULL, 64));
    assert(!d2r_game_session_create(&dst, 0));
    d2r_game_session *s = d2r_game_session_create(&dst, 64); assert(s);
    d2r_video_backend *b = d2r_game_session_capture_backend(s);
    assert(d2r_game_session_pump(s) == 0);
    assert(!b->create_surface(b->ctx, 0, 2));
    assert(!b->create_surface(b->ctx, UINT32_MAX, UINT32_MAX));
    int h = b->create_surface(b->ctx, 2, 2); assert(h > 0);
    submit(b, h, 1); submit(b, h, 2);
    k.fail = 1; assert(d2r_game_session_pump(s) == -2); assert(!k.presents);
    k.fail = 0; assert(d2r_game_session_pump(s) == 1);
    assert(k.presents == 1 && k.pixels[3] == 2 && k.palette.c[0] == 2);
    assert(d2r_game_session_pump(s) == 0);
    uint32_t p[6] = {8, 9, 99, 10, 11, 99};
    d2r_rect r = {1, 0, 1, 2};
    b->upload_indices(b->ctx, h, p, 3, &r); b->present(b->ctx, h);
    assert(d2r_game_session_pump(s) == 1);
    assert(k.pixels[0] == 2 && k.pixels[1] == 9 && k.pixels[2] == 2 && k.pixels[3] == 11);
    r.w = UINT32_MAX;
    b->upload_indices(b->ctx, h, p, 3, &r); b->present(b->ctx, h);
    assert(d2r_game_session_pump(s) == 0); /* reject incomplete bad frame */
    submit(b, h, 7); assert(d2r_game_session_pump(s) == 1); assert(k.pixels[0] == 7);
    int h2 = b->create_surface(b->ctx, 3, 2); assert(h2 > 0 && h2 != h);
    assert(!b->create_surface(b->ctx, 1, 1));
    b->destroy_surface(b->ctx, h);
    r = (d2r_rect){0, 0, 3, 2};
    b->upload_indices(b->ctx, h2, p, 3, &r); b->present(b->ctx, h2);
    b->destroy_surface(b->ctx, h2); /* published frame survives source deletion */
    assert(d2r_game_session_pump(s) == 1);
    assert(k.created == 2 && k.destroyed == 1 && k.pixels[5] == 99);
    h = b->create_surface(b->ctx, 2, 2); submit(b, h, 12);
    d2r_game_session_request_stop(s); assert(d2r_game_session_stopping(s));
    submit(b, h, 13); assert(d2r_game_session_pump(s) == 1); assert(k.pixels[0] == 12);
    assert(!b->create_surface(b->ctx, 1, 1));
    assert(d2r_game_session_destroy(s)); assert(k.created == k.destroyed);
    assert(d2r_game_session_destroy(NULL));
    puts("session: ownership, copy, coalescing, retry, pitch, resize, invalid upload, stop PASS");
}
static int run(d2r_game_session *s, void *user) {
    (void)user;
    assert(d2r_game_session_pump(s) == -1);
    assert(d2r_game_session_try_join(s, NULL) == -1);
    assert(!d2r_game_session_destroy(s));
    d2r_video_backend *b = d2r_game_session_capture_backend(s);
    int h = b->create_surface(b->ctx, 2, 2); assert(h > 0);
    for (uint32_t i = 1; i <= 2000; ++i) { submit(b, h, i); sched_yield(); }
    while (!d2r_game_session_stopping(s)) sched_yield();
    b->destroy_surface(b->ctx, h);
    return 37;
}
static void threaded(void) {
    struct sink k = {0}; k.uniform = 1; d2r_video_backend dst = backend(&k);
    d2r_game_session *s = d2r_game_session_create(&dst, 64); assert(s);
    assert(d2r_game_session_start(s, run, NULL));
    assert(!d2r_game_session_start(s, run, NULL));
    assert(!d2r_game_session_destroy(s));
    assert(d2r_game_session_try_join(s, NULL) == 0);
    time_t deadline = time(NULL) + 10;
    while (k.pixels[0] != 2000) {
        assert(time(NULL) <= deadline);
        assert(d2r_game_session_pump(s) >= 0); sched_yield();
    }
    d2r_game_session_request_stop(s);
    int result = 0, joined;
    do {
        joined = d2r_game_session_try_join(s, &result);
        assert(joined >= 0 && time(NULL) <= deadline); sched_yield();
    } while (!joined);
    assert(result == 37 && k.presents > 0);
    assert(d2r_game_session_destroy(s)); assert(k.created == k.destroyed);
    puts("session: 2000 threaded frames coherent, main-thread callbacks, cooperative join PASS");
}
#ifdef D2R_SESSION_TEST_GDI
struct gdi_fixture { d2r_gdi_present_info info; };
static int gdi_source(void *user, d2r_gdi_present_info *out) {
    *out = ((struct gdi_fixture *)user)->info;
    return 1;
}
static int gdi_run(d2r_game_session *s, void *user) {
    (void)user;
    d2r_memory *m = d2r_mem_create(4096); assert(m);
    uint8_t *bits = d2r_mem_host_ptr(m, 256, 8); assert(bits);
    uint8_t pal[1024] = {0};
    pal[4] = 3; pal[5] = 2; pal[6] = 1;
    bits[0] = 0; bits[1] = 1; bits[4] = 1; bits[5] = 0;
    struct gdi_fixture f = {0};
    f.info.dib = 1; f.info.bits_addr = 256;
    f.info.width = 2; f.info.height = 2; f.info.stride = 4; f.info.bpp = 8;
    f.info.palette = pal; f.info.present_seq = 1; /* bottom-up padded DIB */
    d2r_gdi_bridge_config cfg = {0}; cfg.mem = m;
    cfg.source = gdi_source; cfg.source_user = &f;
    d2r_gdi_bridge *bridge = d2r_gdi_bridge_create(&cfg); assert(bridge);
    assert(d2r_gdi_bridge_install_backend(bridge, d2r_game_session_capture_backend(s)));
    assert(d2r_gdi_bridge_pump(bridge) == D2R_GDI_BRIDGE_PRESENTED);
    memset(bits, 255, 8); memset(pal, 255, sizeof pal);
    d2r_gdi_bridge_destroy(bridge);
    assert(d2r_mem_destroy(m) == 0); /* main drain cannot reference guest memory */
    return 0;
}
static void gdi(void) {
    struct sink k = {0}; d2r_video_backend dst = backend(&k);
    d2r_game_session *s = d2r_game_session_create(&dst, 64); assert(s);
    assert(d2r_game_session_start(s, gdi_run, NULL));
    time_t deadline = time(NULL) + 10;
    int joined;
    do {
        joined = d2r_game_session_try_join(s, NULL);
        assert(joined >= 0 && time(NULL) <= deadline); sched_yield();
    } while (!joined);
    assert(d2r_game_session_pump(s) == 1);
    assert(k.pixels[0] == 0xff030201 && k.pixels[1] == 0xff000000);
    assert(k.pixels[2] == 0xff000000 && k.pixels[3] == 0xff030201);
    assert(d2r_game_session_destroy(s));
    puts("session: guest-thread padded bottom-up GDI capture survives guest teardown PASS");
}
#endif
#ifdef D2R_SESSION_TEST_SDL
static void sdl(const char *path) {
    char err[256];
    d2r_sdl_video *v = d2r_sdl_video_create("session-test", 2, 2, 16, 16, err, sizeof err);
    assert(v); assert(d2r_sdl_video_init_renderer(v, 0, err, sizeof err));
    d2r_game_session *s = d2r_game_session_create(d2r_sdl_video_backend(v), 64); assert(s);
    d2r_video_backend *b = d2r_game_session_capture_backend(s);
    int h = b->create_surface(b->ctx, 2, 2); assert(h > 0);
    submit(b, h, d2r_rgba_pack(255, 0, 0, 255));
    assert(d2r_game_session_pump(s) == 1);
    assert(d2r_sdl_video_save_screenshot(v, path));
    FILE *f = fopen(path, "rb"); assert(f);
    char header[64]; assert(fgets(header, sizeof header, f)); assert(!strcmp(header, "P6\n"));
    assert(fgets(header, sizeof header, f)); assert(!strcmp(header, "16 16\n"));
    assert(fgets(header, sizeof header, f)); assert(!strcmp(header, "255\n"));
    for (int i = 0; i < 256; ++i) {
        assert(fgetc(f) == 255); assert(fgetc(f) == 0); assert(fgetc(f) == 0);
    }
    assert(fgetc(f) == EOF); fclose(f);
    assert(d2r_game_session_destroy(s)); d2r_sdl_video_destroy(v);
    puts("session: SDL main-thread software presentation, 256 red readback pixels PASS");
}
#endif
int main(int argc, char **argv) {
    basic(); threaded();
#ifdef D2R_SESSION_TEST_GDI
    gdi();
#endif
#ifdef D2R_SESSION_TEST_SDL
    assert(argc == 2); sdl(argv[1]);
#else
    (void)argc; (void)argv;
#endif
    return 0;
}
