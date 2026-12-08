/* Authored portable lifecycle fixture. Linux --wrap instrumentation is required:
 * pthread_create, pthread_join, d2r_mem_destroy. No sleeps or guest game bytes.
 * Pass an existing private build directory for temporary synthetic resources. */
#define _POSIX_C_SOURCE 200809L
#include "apple_session.h"
#include "apple_resources.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int entered, release_worker, exited, arm_create, fail_create;
static int joins, releases, permit_release;
static void *(*worker_entry)(void *);
static void *worker_arg;
static pthread_t main_thread;
static d2r_memory *owned_memory;
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __real_pthread_join(pthread_t, void **);
int __real_d2r_mem_destroy(d2r_memory *);
static void *observed_worker(void *unused) {
    (void)unused;
    void *result = worker_entry(worker_arg);
    /* The real frame worker has now published done and its callback result. */
    assert(!pthread_mutex_lock(&lock));
    exited = 1;
    assert(!pthread_cond_broadcast(&changed));
    assert(!pthread_mutex_unlock(&lock));
    return result;
}
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a,
                          void *(*fn)(void *), void *arg) {
    if (!arm_create) return __real_pthread_create(t, a, fn, arg);
    arm_create = 0;
    if (fail_create) { fail_create = 0; return EAGAIN; }
    worker_entry = fn; worker_arg = arg;
    return __real_pthread_create(t, a, observed_worker, NULL);
}
int __wrap_pthread_join(pthread_t t, void **result) {
    assert(pthread_equal(main_thread, pthread_self()));
    int rc = __real_pthread_join(t, result);
    assert(!rc); ++joins;
    return rc;
}
int __wrap_d2r_mem_destroy(d2r_memory *memory) {
    assert(pthread_equal(main_thread, pthread_self()));
    assert(permit_release && memory == owned_memory && releases == 0);
    int rc = __real_d2r_mem_destroy(memory);
    assert(!rc); ++releases;
    return rc;
}
static void wait_flag(int *flag) {
    assert(!pthread_mutex_lock(&lock));
    while (!*flag) assert(!pthread_cond_wait(&changed, &lock));
    assert(!pthread_mutex_unlock(&lock));
}
typedef struct fixture {
    d2r_apple_resources resources;
    d2r_apple_user32_input input;
    d2r_u32_host *host;
    int expect_stop, result, opens, starts, closes, rollback;
    int surfaces, destroyed, uploads, presents;
    d2r_dsound_output_render_fn render;
    void *render_user;
} fixture;
static void on_main(void) { assert(pthread_equal(main_thread, pthread_self())); }
static void *audio_open(void *user, d2r_dsound_output_render_fn render, void *render_user) {
    fixture *f = user; on_main(); ++f->opens;
    f->render = render; f->render_user = render_user; return f;
}
static int audio_start(void *user, void *stream) {
    fixture *f = user; on_main(); assert(stream == f); ++f->starts; return 0;
}
static void audio_close(void *user, void *stream) {
    fixture *f = user; on_main(); assert(stream == f);
    if (!f->rollback) {
        assert(joins == 1 && exited && f->input.host == f->host);
        assert(f->destroyed == 0); /* Destination and arena still alive. */
    }
    assert(releases == 0 && f->resources.memory == owned_memory);
    assert(d2r_load8(owned_memory, 0x401000, 0) == 'a');
    assert(!d2r_mem_is_free(owned_memory, D2R_DSOUND_REGION, 4096));
    float samples[8]; f->render(f->render_user, samples, 4);
    for (unsigned i = 0; i < 8; ++i) assert(samples[i] == 0.0f);
    ++f->closes;
}
static const d2r_dsound_output_hooks hooks = {audio_open, audio_start, audio_close};
static int surface_create(void *user, uint32_t w, uint32_t h) {
    fixture *f = user; on_main(); assert(w == 1 && h == 1);
    assert(++f->surfaces == 1); return 7;
}
static void surface_destroy(void *user, int handle) {
    fixture *f = user; on_main(); assert(handle == 7 && ++f->destroyed == 1);
    assert(joins == 1 && f->closes == f->opens && !f->input.host && !releases);
}
static void palette(void *user, const d2r_palette *p) { (void)user; on_main(); assert(p); }
static void upload(void *user, int handle, const uint32_t *p, uint32_t pitch, const d2r_rect *r) {
    fixture *f = user; on_main();
    assert(handle == 7 && pitch == 1 && r->w == 1 && r->h == 1 && p[0] == 23);
    ++f->uploads;
}
static void present(void *user, int handle) {
    fixture *f = user; on_main(); assert(handle == 7); ++f->presents;
}
static int guest(d2r_apple_session *s, void *user) {
    fixture *f = user; int sentinel = 12345;
    assert(d2r_apple_session_poll_completion(s, &sentinel) == -1 && sentinel == 12345);
    assert(d2r_apple_session_try_join(s, &sentinel) == -1 && sentinel == 12345);
    assert(!d2r_apple_session_destroy(s));
    d2r_video_backend *b = d2r_apple_session_capture_backend(s);
    int handle = b->create_surface(b->ctx, 1, 1); assert(handle > 0);
    uint32_t pixel = 23; d2r_rect rect = {0, 0, 1, 1};
    b->upload_indices(b->ctx, handle, &pixel, 1, &rect);
    b->present(b->ctx, handle); b->destroy_surface(b->ctx, handle);
    assert(!pthread_mutex_lock(&lock)); entered = 1;
    assert(!pthread_cond_broadcast(&changed));
    while (!release_worker) assert(!pthread_cond_wait(&changed, &lock));
    assert(!pthread_mutex_unlock(&lock));
    assert(d2r_apple_session_stopping(s) == f->expect_stop);
    assert(d2r_apple_session_checkpoint(s) == !f->expect_stop);
    assert(d2r_load8(f->resources.memory, 0x401000, 0) == 'a');
    return f->result;
}

/* Same authored minimal PE/empty-listfile MPQ format as resources_test.c;
 * these bytes are generated test structure, never extracted game content. */
static unsigned char pe[1024];
static void put16(size_t i, unsigned v) { pe[i] = v; pe[i + 1] = v >> 8; }
static void put32(size_t i, unsigned v) { put16(i, v); put16(i + 2, v >> 16); }
static void make_pe(void) {
    memcpy(pe, "MZ", 2); put32(60, 64); memcpy(pe + 64, "PE", 2);
    put16(68, 0x14c); put16(70, 1); put16(84, 224); put16(86, 0x102);
    put16(88, 0x10b); put32(104, 0x1000); put32(116, 0x400000);
    put32(120, 0x1000); put32(124, 0x200); put32(144, 0x2000);
    put32(148, 0x200); put32(180, 16);
    memcpy(pe + 312, ".data", 5); put32(320, 0x1000); put32(324, 0x1000);
    put32(328, 0x200); put32(332, 0x200); put32(348, 0xc0000040);
    memcpy(pe + 512, "authored session fixture", 24);
}
static void path_for(char *out, size_t n, const char *root, const char *name) {
    int size = snprintf(out, n, "%s/%s", root, name); assert(size > 0 && (size_t)size < n);
}
static void write_file(const char *root, const char *name, const void *bytes, size_t n) {
    char path[1024]; path_for(path, sizeof path, root, name);
    FILE *fp = fopen(path, "wb"); assert(fp);
    assert(fwrite(bytes, 1, n, fp) == n); assert(!fclose(fp));
}
static int verify(const void *bytes, size_t n, void *user, char *error, size_t cap) {
    (void)user; (void)error; (void)cap;
    return n == sizeof pe && !memcmp(bytes, pe, n);
}
static void run_case(const char *root, int mode, int join_first) {
    fixture f = {.expect_stop = mode == 1, .result = mode ? -37 : 29};
    entered = release_worker = exited = joins = releases = permit_release = 0;
    assert(d2r_apple_resources_prepare(&f.resources, root, verify, NULL, NULL, 0));
    owned_memory = f.resources.memory;
    assert(f.resources.state == D2R_APPLE_RESOURCES_PREPARED && f.resources.image);
    assert(!d2r_dsound_init(owned_memory, D2R_DSOUND_MIX));
    d2r_apple_controls controls;
    d2r_apple_user32_input_init(&f.input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *gate = d2r_apple_lifecycle_create(NULL, NULL); assert(gate);
    d2r_video_backend dst = {"authored", &f, surface_create, surface_destroy, palette, upload, present};
    d2r_apple_session *s = d2r_apple_session_create(&dst, 1, gate, &f.input); assert(s);
    int result = 12345;
    assert(d2r_apple_session_poll_completion(s, &result) == 0 && result == 12345);
    assert(d2r_apple_session_try_join(s, NULL) == 1 && !joins);
    assert(d2r_apple_session_open_audio(s, &hooks, &f));
    d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    f.host = d2r_u32_host_create(&cfg, NULL); assert(f.host);
    if (mode == 3) {
        f.rollback = fail_create = arm_create = 1;
        assert(!d2r_apple_session_start(s, f.host, guest, &f));
        assert(!f.input.host && f.closes == 1 && !joins && !entered);
        assert(!d2r_apple_session_poll_completion(s, &result) && result == 12345);
        f.rollback = 0;
        assert(d2r_apple_session_open_audio(s, &hooks, &f));
    }
    arm_create = 1;
    assert(d2r_apple_session_start(s, f.host, guest, &f));
    wait_flag(&entered);
    assert(!d2r_apple_session_start(s, f.host, guest, &f));
    assert(!d2r_apple_session_poll_completion(s, &result) && result == 12345);
    assert(!d2r_apple_session_try_join(s, &result) && result == 12345);
    assert(!d2r_apple_session_destroy(s));
    assert(d2r_apple_session_pump(s, 1) == 1 && f.presents == 1 && f.uploads == 1);
    if (mode == 1) {
        assert(d2r_apple_session_stop(s)); assert(d2r_apple_session_stop(s));
        assert(!d2r_apple_session_poll_completion(s, &result) && result == 12345);
        assert(!d2r_apple_session_destroy(s));
    }
    assert(f.input.host == f.host && f.closes == (mode == 3) && !joins && !releases);
    assert(!pthread_mutex_lock(&lock)); release_worker = 1;
    assert(!pthread_cond_broadcast(&changed)); assert(!pthread_mutex_unlock(&lock));
    wait_flag(&exited);
    if (mode == 2) assert(d2r_apple_session_stop(s)); /* Completed, not yet reaped. */
    assert((join_first ? d2r_apple_session_try_join(s, &result) :
                        d2r_apple_session_poll_completion(s, &result)) == 1);
    assert(result == f.result && joins == 1 && f.closes == f.opens && !f.input.host);
    d2r_apple_lifecycle_status status;
    d2r_apple_lifecycle_snapshot(gate, &status);
    assert(status.stopping == (mode == 1 || mode == 2));
    assert(!status.save_requested && !status.save_completed);
    for (int i = 0; i < 8; ++i) {
        result = 12345;
        assert(d2r_apple_session_poll_completion(s, &result) == 1 && result == f.result);
        assert(d2r_apple_session_try_join(s, NULL) == 1);
        assert(d2r_apple_session_poll_completion(s, NULL) == 1);
    }
    assert(!d2r_apple_session_start(s, f.host, guest, &f)); /* One-shot, even joined. */
    assert(d2r_apple_session_stop(s));
    assert(d2r_apple_session_poll_completion(s, &result) == 1 && result == f.result);
    assert(joins == 1 && f.closes == f.opens && !releases && !f.destroyed);
    assert(d2r_apple_session_destroy(s) && f.destroyed == 1);
    d2r_u32_host_destroy(f.host); d2r_apple_lifecycle_destroy(gate);
    d2r_dsound_shutdown(); assert(f.closes == f.opens);
    assert(d2r_mem_is_free(owned_memory, D2R_DSOUND_REGION, 4096));
    permit_release = 1;
    assert(d2r_apple_resources_destroy(&f.resources, NULL, 0));
    assert(d2r_apple_resources_destroy(&f.resources, NULL, 0));
    assert(releases == 1 && !f.resources.memory && !f.resources.image);
    assert(f.resources.state == D2R_APPLE_RESOURCES_EMPTY);
}
int main(int argc, char **argv) {
    assert(argc == 2 && SDL_Init(0)); main_thread = pthread_self();
    char root[1024], path[1024];
    path_for(root, sizeof root, argv[1], "session-XXXXXX"); assert(mkdtemp(root));
    static const unsigned char mpq[] = {0x4d,0x50,0x51,0x1a,0x20,0,0,0,0x42,0,0,0,0,0,3,0,0x32,0,0,0,0x22,0,0,0,1,0,0,0,1,0,0,0,0x0d,0x0a,0xab,0x67,0x48,0x3d,0xa3,0xd3,8,0xca,0xd7,0xba,0x35,0xf8,0x0d,0x72,0x33,0xe9,0xdc,0xb6,0x59,0x7b,0x4f,7,0xa9,0x2b,0x1c,0xc0,0x40,0x59,0x47,0x26,0x68,0x25};
    make_pe(); write_file(root, "Game.exe", pe, sizeof pe);
    for (size_t i = 0; i < d2r_apple_asset_count; ++i)
        if (d2r_apple_assets[i].required && strcmp(d2r_apple_assets[i].name, "Game.exe"))
            write_file(root, d2r_apple_assets[i].name, mpq, sizeof mpq);
    for (int repeat = 0; repeat < 4; ++repeat)
        for (int mode = 0; mode < 4; ++mode) run_case(root, mode, repeat % 2);
    for (size_t i = 0; i < d2r_apple_asset_count; ++i) if (d2r_apple_assets[i].required) {
        path_for(path, sizeof path, root, d2r_apple_assets[i].name); assert(!unlink(path));
    }
    assert(!rmdir(root)); assert(d2r_apple_session_destroy(NULL));
    SDL_Quit();
    puts("session completion: PASS (16 lifetimes; natural/stop/late-stop/create-retry; poll/join idempotence; one join, output close, surface release and arena release per successful lifetime)");
    return 0;
}
