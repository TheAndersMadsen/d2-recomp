/* Authored native producers and output, real session/DSOUND/input. Linux wrap
 * instrumentation observes primary join; no runtime-group or Apple claim. */
#define _POSIX_C_SOURCE 200809L
#include "apple_session.h"
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); _Exit(1); } } while (0)
typedef struct fixture {
    pthread_t owner, primary, child, output;
    d2r_apple_session *session;
    d2r_apple_user32_input input;
    d2r_memory *memory;
    d2r_dsound_output_render_fn render;
    void *render_user;
    atomic_int primary_release, child_release, child_done, output_release, output_done;
    atomic_int worker_entered, output_entered;
    int primary_joins, child_joins, closes, calls, mode, rollback, destroyed;
    int fail_fence, invalid_fence;
} fixture;
static fixture *current;
static int arm_create, fail_create, fail_join;
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __real_pthread_join(pthread_t, void **);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *u) {
    if (arm_create) {
        arm_create = 0;
        if (fail_create) { fail_create = 0; return EAGAIN; }
        int rc = __real_pthread_create(t, a, fn, u);
        if (!rc) current->primary = *t;
        return rc;
    }
    return __real_pthread_create(t, a, fn, u);
}
int __wrap_pthread_join(pthread_t t, void **out) {
    CHECK(pthread_equal(current->owner, pthread_self()));
    if (pthread_equal(t, current->primary) && !current->primary_joins) {
        if (fail_join) { fail_join = 0; return EINVAL; }
        int rc = __real_pthread_join(t, out);
        if (!rc) ++current->primary_joins;
        return rc;
    }
    return __real_pthread_join(t, out);
}
static void wait_for(atomic_int *flag) { while (!atomic_load(flag)) sched_yield(); }
static void *child(void *u) {
    fixture *f = u;
    wait_for(&f->child_release);
    CHECK(d2r_mem_is_mapped(f->memory, D2R_DSOUND_REGION, 4096));
    atomic_store(&f->child_done, 1);
    return NULL;
}
static void *output(void *u) {
    fixture *f = u;
    atomic_store(&f->output_entered, 1);
    wait_for(&f->output_release);
    CHECK(d2r_mem_is_mapped(f->memory, D2R_DSOUND_REGION, 4096));
    float pcm[8]; f->render(f->render_user, pcm, 4);
    for (int i = 0; i < 8; ++i) CHECK(pcm[i] == 0);
    atomic_store(&f->output_done, 1);
    return NULL;
}
static void *audio_open(void *u, d2r_dsound_output_render_fn fn, void *ctx) {
    fixture *f = u; f->render = fn; f->render_user = ctx; return f;
}
static int audio_start(void *u, void *stream) {
    fixture *f = u; CHECK(stream == f);
    atomic_store(&f->output_release, 0); atomic_store(&f->output_done, 0);
    atomic_store(&f->output_entered, 0);
    CHECK(!pthread_create(&f->output, NULL, output, f));
    wait_for(&f->output_entered); return 0;
}
static void audio_close(void *u, void *stream) {
    fixture *f = u; CHECK(stream == f && pthread_equal(f->owner, pthread_self()));
    if (!f->rollback) {
        CHECK(f->primary_joins == 1 && f->input.host && !f->destroyed);
        CHECK(f->mode == 0 || f->child_joins == 1);
        CHECK(d2r_apple_session_try_join(f->session, NULL) == -1);
        CHECK(!d2r_apple_session_destroy(f->session));
    }
    CHECK(!atomic_load(&f->output_done));
    atomic_store(&f->output_release, 1);
    CHECK(!pthread_join(f->output, NULL));
    CHECK(atomic_load(&f->output_done)); ++f->closes;
}
static const d2r_dsound_output_hooks hooks = {audio_open, audio_start, audio_close};
static d2r_apple_completion_status fence(d2r_apple_session *s, void *u) {
    fixture *f = u; ++f->calls;
    CHECK(pthread_equal(f->owner, pthread_self()) && f->primary_joins == 1);
    CHECK(f->input.host && f->closes == (f->mode == 3) && !f->destroyed);
    CHECK(!atomic_load(&f->output_done));
    int result = 991;
    CHECK(d2r_apple_session_poll_completion(s, &result) == -1 && result == 991);
    CHECK(!d2r_apple_session_destroy(s));
    CHECK(!d2r_apple_session_set_completion_fence(s, NULL, NULL));
    if (f->invalid_fence) return (d2r_apple_completion_status)73;
    if (f->fail_fence) return D2R_APPLE_COMPLETION_FAILED;
    if (!atomic_load(&f->child_done)) return D2R_APPLE_COMPLETION_PENDING;
    CHECK(!pthread_join(f->child, NULL)); ++f->child_joins;
    return D2R_APPLE_COMPLETION_READY;
}
static int worker(d2r_apple_session *s, void *u) {
    fixture *f = u; int result = 991;
    CHECK(d2r_apple_session_try_join(s, &result) == -1 && result == 991);
    CHECK(!d2r_apple_session_set_completion_fence(s, fence, f));
    CHECK(!d2r_apple_session_destroy(s));
    if (f->mode) CHECK(!pthread_create(&f->child, NULL, child, f));
    d2r_video_backend *b = d2r_apple_session_capture_backend(s);
    int h = b->create_surface(b->ctx, 1, 1); CHECK(h);
    uint32_t pixel = 23; d2r_rect r = {0, 0, 1, 1};
    b->upload_indices(b->ctx, h, &pixel, 1, &r); b->present(b->ctx, h);
    b->destroy_surface(b->ctx, h);
    atomic_store(&f->worker_entered, 1); wait_for(&f->primary_release);
    return 39;
}
static int create(void *u, uint32_t w, uint32_t h) { (void)u; CHECK(w == 1 && h == 1); return 1; }
static void destroy(void *u, int h) {
    fixture *f = u; CHECK(h == 1 && !f->input.host && f->closes == 1 + (f->mode == 3));
    CHECK(atomic_load(&f->output_done)); ++f->destroyed;
}
static void palette(void *u, const d2r_palette *p) { (void)u; (void)p; }
static void upload(void *u, int h, const uint32_t *p, uint32_t pitch, const d2r_rect *r) {
    (void)u; CHECK(h == 1 && *p == 23 && pitch == 1 && r->w == 1);
}
static void present(void *u, int h) { (void)u; CHECK(h == 1); }
static void run_case(int mode) {
    fixture f = {.owner = pthread_self(), .mode = mode}; current = &f;
    f.memory = d2r_mem_reserve(); CHECK(f.memory);
    CHECK(!d2r_dsound_init(f.memory, D2R_DSOUND_MIX));
    d2r_apple_controls controls;
    d2r_apple_user32_input_init(&f.input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *life = d2r_apple_lifecycle_create(NULL, NULL); CHECK(life);
    d2r_video_backend dst = {"authored", &f, create, destroy, palette, upload, present};
    f.session = d2r_apple_session_create(&dst, 1, life, &f.input); CHECK(f.session);
    if (mode) CHECK(d2r_apple_session_set_completion_fence(f.session, fence, &f));
    int result = 991;
    CHECK(!d2r_apple_session_poll_completion(f.session, &result) && result == 991);
    CHECK(d2r_apple_session_try_join(f.session, NULL) == 1 && !f.calls);
    d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL); CHECK(host);
    CHECK(d2r_apple_session_open_audio(f.session, &hooks, &f));
    if (mode == 3) {
        arm_create = fail_create = f.rollback = 1;
        CHECK(!d2r_apple_session_start(f.session, host, worker, &f));
        CHECK(f.closes == 1 && !f.calls && !f.input.host);
        CHECK(!d2r_apple_session_poll_completion(f.session, &result) && result == 991);
        f.rollback = 0;
        CHECK(d2r_apple_session_open_audio(f.session, &hooks, &f));
    }
    arm_create = 1;
    CHECK(d2r_apple_session_start(f.session, host, worker, &f));
    wait_for(&f.worker_entered);
    CHECK(!d2r_apple_session_poll_completion(f.session, &result) && result == 991);
    CHECK(!f.calls && !d2r_apple_session_destroy(f.session));
    CHECK(d2r_apple_session_pump(f.session, 1) == 1);
    if (mode == 2) { CHECK(d2r_apple_session_stop(f.session)); CHECK(d2r_apple_session_stop(f.session)); }
    fail_join = 1; atomic_store(&f.primary_release, 1);
    int rc;
    do { rc = d2r_apple_session_try_join(f.session, &result); sched_yield(); } while (rc == 0);
    CHECK(rc == -1 && !f.calls && result == 991);
    rc = d2r_apple_session_poll_completion(f.session, &result);
    if (mode) {
        CHECK(rc == 0 && f.primary_joins == 1 && f.calls == 1 && result == 991);
        for (int i = 0; i < 3; ++i) CHECK(!d2r_apple_session_try_join(f.session, &result));
        f.fail_fence = 1;
        CHECK(d2r_apple_session_poll_completion(f.session, &result) == -2 && result == 991);
        f.fail_fence = 0; f.invalid_fence = 1;
        CHECK(d2r_apple_session_try_join(f.session, &result) == -2 && result == 991);
        f.invalid_fence = 0;
        CHECK(f.input.host == host && !f.destroyed && f.closes == (mode == 3));
        CHECK(!d2r_apple_session_destroy(f.session));
        CHECK(d2r_apple_session_pump(f.session, 0) == 0);
        atomic_store(&f.child_release, 1); wait_for(&f.child_done);
        CHECK(d2r_apple_session_poll_completion(f.session, &result) == 1);
    } else CHECK(rc == 1);
    CHECK(result == 39 && !f.input.host && f.primary_joins == 1);
    int calls = f.calls;
    for (int i = 0; i < 4; ++i) {
        CHECK(d2r_apple_session_try_join(f.session, NULL) == 1);
        CHECK(d2r_apple_session_poll_completion(f.session, &result) == 1 && result == 39);
    }
    CHECK(f.calls == calls && !d2r_apple_session_start(f.session, host, worker, &f));
    CHECK(d2r_apple_session_destroy(f.session) && f.destroyed == 1);
    d2r_u32_host_destroy(host); d2r_apple_lifecycle_destroy(life);
    d2r_dsound_shutdown(); CHECK(!d2r_mem_destroy(f.memory));
    printf("PASS mode %d: primary join once, fence calls %d, output closes %d, arena last\n", mode, calls, f.closes);
}
static void unstarted(void) {
    fixture f = {.owner = pthread_self(), .rollback = 1}; current = &f;
    f.memory = d2r_mem_reserve(); CHECK(f.memory);
    CHECK(!d2r_dsound_init(f.memory, D2R_DSOUND_MIX));
    d2r_apple_controls controls;
    d2r_apple_user32_input_init(&f.input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *life = d2r_apple_lifecycle_create(NULL, NULL); CHECK(life);
    d2r_video_backend dst = {"authored", &f, create, destroy, palette, upload, present};
    f.session = d2r_apple_session_create(&dst, 1, life, &f.input); CHECK(f.session);
    CHECK(d2r_apple_session_set_completion_fence(f.session, fence, &f));
    CHECK(d2r_apple_session_set_completion_fence(f.session, NULL, NULL));
    CHECK(d2r_apple_session_set_completion_fence(f.session, fence, &f));
    CHECK(d2r_apple_session_open_audio(f.session, &hooks, &f));
    CHECK(!d2r_apple_session_start(f.session, NULL, worker, &f));
    CHECK(f.closes == 1 && !f.calls && !f.input.host);
    CHECK(d2r_apple_session_open_audio(f.session, &hooks, &f));
    CHECK(d2r_apple_session_destroy(f.session));
    CHECK(f.closes == 2 && !f.calls && !f.destroyed);
    d2r_apple_lifecycle_destroy(life); d2r_dsound_shutdown();
    CHECK(!d2r_mem_destroy(f.memory));
    puts("PASS unstarted: clear fence, invalid start rollback, destroy without callback");
}
int main(void) {
    unstarted();
    for (int mode = 0; mode < 4; ++mode) run_case(mode);
    puts("PASS apple completion fence: legacy/natural/cancel/start-retry; pending/error retention; owner/reentry; real child and output joins");
    return 0;
}
