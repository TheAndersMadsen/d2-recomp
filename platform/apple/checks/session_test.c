/* Real session + borrowed USER32 + cooperative gate, synthetic destination. */
#include "apple_session.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#ifdef D2R_TEST_JOIN_WRAP
static atomic_int join_calls;
int __real_pthread_join(pthread_t thread, void **result);
int __wrap_pthread_join(pthread_t thread, void **result) {
    atomic_fetch_add(&join_calls, 1);
    return __real_pthread_join(thread, result);
}
#endif
static pthread_t main_thread;
static atomic_int saves, completed, go;
static int presents, destroyed, fail_create;
static uint32_t pixel;
static d2r_apple_session *foreign_session;
static void *reject_checkpoint(void *user) {
    assert(!d2r_apple_session_checkpoint(user));
    return NULL;
}
static void main_only(void) { assert(pthread_equal(main_thread, pthread_self())); }
static int create(void *ctx, uint32_t w, uint32_t h) {
    main_only(); assert(ctx == &pixel && w == 1 && h == 1);
    if (fail_create) { fail_create = 0; return 0; }
    return 1;
}
static void destroy(void *ctx, int h) {
    main_only(); assert(ctx == &pixel && h == 1); ++destroyed;
}
static void palette(void *ctx, const d2r_palette *p) {
    main_only(); assert(ctx == &pixel && p);
}
static void upload(void *ctx, int h, const uint32_t *p, uint32_t pitch,
                   const d2r_rect *r) {
    main_only(); assert(ctx == &pixel && h == 1 && pitch == 1 && r->w == 1);
    pixel = *p;
}
static void present(void *ctx, int h) {
    main_only(); assert(ctx == &pixel && h == 1); ++presents;
}
static int save(void *user) {
    assert(user == &pixel && !pthread_equal(main_thread, pthread_self()));
    atomic_fetch_add(&saves, 1);
    return 17;
}
static int run(d2r_apple_session *s, void *user) {
    assert(user == &pixel && !pthread_equal(main_thread, pthread_self()));
    assert(!d2r_apple_session_checkpoint(foreign_session));
    pthread_t child;
    assert(!pthread_create(&child, NULL, reject_checkpoint, s));
    assert(!pthread_join(child, NULL));
    /* Reject main-owned operations before they touch input or lifecycle. */
    assert(d2r_apple_session_pump(s, 1) == -1);
    assert(d2r_apple_session_try_join(s, NULL) == -1);
    int untouched = 123;
    assert(d2r_apple_session_poll_completion(s, &untouched) == -1 && untouched == 123);
    assert(!d2r_apple_session_stop(s) && !d2r_apple_session_destroy(s));
    d2r_video_backend *b = d2r_apple_session_capture_backend(s);
    int h = b->create_surface(b->ctx, 1, 1); assert(h > 0);
    uint32_t src = 0xff563412;
    d2r_rect rect = {0, 0, 1, 1};
    b->upload_indices(b->ctx, h, &src, 1, &rect);
    b->present(b->ctx, h);
    src = 0; /* only the captured copy may reach main */
    b->destroy_surface(b->ctx, h);
    atomic_store(&completed, 1);
    Uint64 until = SDL_GetTicks() + 5000;
    while (!atomic_load(&go)) { assert(SDL_GetTicks() < until); SDL_Delay(1); }
    assert(!d2r_apple_session_checkpoint(s)); /* stop wakes a parked gate */
    assert(d2r_apple_session_stopping(s));
    return 73;
}
static int natural(d2r_apple_session *s, void *user) {
    assert(user == &pixel && d2r_apple_session_checkpoint(s));
    return -29;
}
static void drain(d2r_u32_host *host) {
    d2r_host_msg msg;
    while (d2r_u32_host_peek(host, &msg, 1)) {}
}
static void wait_flag(atomic_int *flag) {
    Uint64 until = SDL_GetTicks() + 5000;
    while (!atomic_load(flag)) { assert(SDL_GetTicks() < until); SDL_Delay(1); }
}
static int join(d2r_apple_session *s) {
    int result = -1, state;
    Uint64 until = SDL_GetTicks() + 5000;
    while (!(state = d2r_apple_session_try_join(s, &result))) {
        assert(SDL_GetTicks() < until);
        assert(d2r_apple_session_pump(s, 0) == 0); SDL_Delay(1);
    }
    assert(state == 1); return result;
}
int main(void) {
    assert(SDL_Init(0)); main_thread = pthread_self();
    d2r_video_backend dst = {"synthetic", &pixel, create, destroy, palette, upload, present};
    d2r_apple_controls controls;
    d2r_apple_user32_input input;
    d2r_apple_user32_input_init(&input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *gate = d2r_apple_lifecycle_create(save, &pixel);
    assert(gate);
    d2r_apple_session *s = d2r_apple_session_create(&dst, 1, gate, &input);
    assert(s && !d2r_apple_session_create(&dst, 1, NULL, &input));
    int result = 123;
    assert(d2r_apple_session_poll_completion(NULL, &result) == -1 && result == 123);
    assert(d2r_apple_session_poll_completion(s, &result) == 0 && result == 123);
    assert(d2r_apple_session_try_join(s, NULL) == 1);
    assert(d2r_apple_session_poll_completion(s, &result) == 0 && result == 123);
    assert(!d2r_apple_session_checkpoint(NULL));
    assert(!d2r_apple_session_checkpoint(s)); /* unstarted, main */
    d2r_apple_controls other_controls;
    d2r_apple_user32_input other_input;
    d2r_apple_user32_input_init(&other_input, &other_controls, NULL, NULL, NULL);
    foreign_session = d2r_apple_session_create(&dst, 1, gate, &other_input);
    assert(foreign_session);
    d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL); assert(host);
    assert(!d2r_apple_session_start(s, NULL, run, &pixel) && !input.host);
    assert(!d2r_apple_session_start(s, host, NULL, &pixel) && !input.host);
    assert(d2r_apple_session_start(s, host, run, &pixel) && input.host == host);
    assert(!d2r_apple_session_start(s, host, run, &pixel));
    wait_flag(&completed);
    assert(!d2r_apple_session_destroy(s));
    assert(d2r_apple_session_try_join(s, NULL) == 0 && input.host == host);
    assert(d2r_apple_session_poll_completion(s, &result) == 0 && result == 123);
    assert(d2r_apple_session_pump(s, 0) == 0 && !presents);
    fail_create = 1;
    assert(d2r_apple_session_pump(s, 1) == -2 && !presents);
    assert(d2r_apple_session_pump(s, 1) == 1);
    assert(pixel == 0xff563412 && presents == 1);
    assert(d2r_apple_session_pump(s, 1) == 0);
    d2r_apple_controls_action(&controls, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_OVERLAY, 1);
    drain(host);
    d2r_user32_backend backend; d2r_u32_host_backend(host, &backend);
    assert(backend.async_key_state(backend.user, D2R_VK_SHIFT) & 0x8000);
    d2r_host_msg filler = {0}; unsigned filled = 0;
    while (d2r_u32_host_post(host, &filler)) assert(++filled < 10000);
    d2r_apple_user32_input_cancel(&input);
    /* Model guest draining BEFORE allowing it to park. Main services release
     * retries even with presentation disabled. This is not a guest-wide fence. */
    drain(host);
    assert(d2r_apple_session_pump(s, 0) == 0);
    drain(host);
    assert(!(backend.async_key_state(backend.user, D2R_VK_SHIFT) & 0x8000));
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_BACKGROUND, 1);
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_BACKGROUND, 1);
    /* Pending save must not execute or park on main or a guest child. The
     * real worker is held at go, so lifecycle effects are deterministic. */
    assert(!d2r_apple_session_checkpoint(s));
    pthread_t unrelated;
    assert(!pthread_create(&unrelated, NULL, reject_checkpoint, s));
    assert(!pthread_join(unrelated, NULL));
    d2r_apple_lifecycle_status status;
    d2r_apple_lifecycle_snapshot(gate, &status);
    assert(status.save_requested == 1 && status.save_completed == 0);
    assert(!status.parked && atomic_load(&saves) == 0);
    atomic_store(&go, 1);
    Uint64 until = SDL_GetTicks() + 5000;
    do {
        assert(SDL_GetTicks() < until); SDL_Delay(1);
        d2r_apple_lifecycle_snapshot(gate, &status);
    } while (!status.parked);
    assert(atomic_load(&saves) == 1 && status.save_result == 17);
    assert(status.save_requested == 1 && status.save_completed == 1);
    assert(d2r_apple_session_pump(s, 0) == 0);
    assert(d2r_apple_session_stop(s) && d2r_apple_session_stop(s));
    assert(join(s) == 73 && !input.host);
    assert(!d2r_apple_session_checkpoint(s)); /* joined */
    assert(d2r_apple_session_destroy(s) && destroyed == 1);
    assert(d2r_apple_session_destroy(foreign_session));
    foreign_session = NULL;
    d2r_u32_host_destroy(host); /* deliberately after detachment */
    d2r_apple_lifecycle_destroy(gate);
    gate = d2r_apple_lifecycle_create(NULL, NULL); assert(gate);
    s = d2r_apple_session_create(&dst, 1, gate, &input); assert(s);
    host = d2r_u32_host_create(&cfg, NULL); assert(host);
    assert(d2r_apple_session_start(s, host, natural, &pixel));
    #ifdef D2R_TEST_JOIN_WRAP
    int joins_before = atomic_load(&join_calls);
#endif
    result = 123;
    until = SDL_GetTicks() + 5000;
    while (!d2r_apple_session_poll_completion(s, &result)) {
        assert(result == 123 && SDL_GetTicks() < until);
        SDL_Delay(1);
    }
    assert(result == -29 && !input.host && !d2r_apple_session_stopping(s));
    for (int i = 0; i < 3; ++i) {
        result = 123;
        assert(d2r_apple_session_poll_completion(s, &result) == 1 && result == -29);
        assert(join(s) == -29);
    }
    assert(d2r_apple_session_stop(s));
    assert(d2r_apple_session_poll_completion(s, &result) == 1 && result == -29);
#ifdef D2R_TEST_JOIN_WRAP
    assert(atomic_load(&join_calls) == joins_before + 1);
#endif
    assert(!d2r_apple_session_checkpoint(s)); /* natural exit, gate still open */
    assert(!d2r_apple_session_start(s, host, natural, &pixel));
    assert(d2r_apple_session_destroy(s)); d2r_u32_host_destroy(host);
    s = d2r_apple_session_create(&dst, 1, gate, &input); assert(s);
    assert(d2r_apple_session_stop(s));
    assert(!d2r_apple_session_start(s, NULL, natural, &pixel));
    assert(join(s) == 0 && d2r_apple_session_destroy(s));
    d2r_apple_lifecycle_destroy(gate);
    assert(d2r_apple_session_destroy(NULL));
    SDL_Quit();
    puts("apple session: PASS (main presentation/retry, borrowed input/release, save/park/stop wake, join/detach, natural exit, thread guards, checkpoint owner isolation, completion poll/result, single join)");
    return 0;
}
