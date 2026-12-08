/* Synthetic guest PCM, real DirectSound/SDL, explicit lifetime assertions. */
#include "apple_session.h"
#include "apple_audio.h"
#ifdef D2R_TEST_BINDING_AUDIO
#include "game_audio_binding.h"
#endif
#include "sdl_audio.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#ifdef D2R_TEST_PTHREAD_WRAP
static int fail_thread;
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a,
                          void *(*fn)(void *), void *u) {
    if (fail_thread) { fail_thread = 0; return 11; }
    return __real_pthread_create(t, a, fn, u);
}
#endif
#define DATA 0x10000000u
#define OUT (DATA + 256u)
static d2r_memory *mem;
static d2r_cpu cpu;
static pthread_t main_thread;
static atomic_int guest_done, release_guest, callbacks;
static uint32_t rd(uint32_t a) { return d2r_load32(mem, a, 0); }
static void wr(uint32_t a, uint32_t v) { d2r_store32(mem, a, v, 0); }
static uint32_t invoke(uint32_t target, const uint32_t *args, unsigned n) {
    uint32_t esp = D2R_MAIN_ESP - 4 * (n + 1);
    wr(esp, 0x00401000u);
    for (unsigned i = 0; i < n; ++i) wr(esp + 4 + 4 * i, args[i]);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp);
    d2r_dispatch(&cpu, target, 0x00401000u);
    assert(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    return (uint32_t)d2r_reg_get(&cpu, D2R_REG_EAX, 4);
}
static uint32_t com(uint32_t object, unsigned slot, const uint32_t *args, unsigned n) {
    uint32_t all[8] = {object};
    if (n) memcpy(all + 1, args, n * sizeof *args);
    return invoke(rd(rd(object) + 4 * slot), all, n + 1);
}
static void make_sound(void) {
    uint32_t create[] = {0, OUT, 0};
    assert(!invoke(D2R_DSOUND_CREATE_VA, create, 3));
    uint32_t device = rd(OUT);
    wr(DATA, 20); wr(DATA + 4, 0xe0); wr(DATA + 8, 64);
    wr(DATA + 16, DATA + 64);
    d2r_store16(mem, DATA + 64, 1, 0); d2r_store16(mem, DATA + 66, 1, 0);
    wr(DATA + 68, 48000); wr(DATA + 72, 96000);
    d2r_store16(mem, DATA + 76, 2, 0); d2r_store16(mem, DATA + 78, 16, 0);
    uint32_t desc[] = {DATA, OUT, 0};
    assert(!com(device, 3, desc, 3));
    uint32_t buffer = rd(OUT);
    uint32_t lock[] = {0, 64, OUT, OUT + 4, OUT + 8, OUT + 12, 0};
    assert(!com(buffer, 11, lock, 7));
    uint32_t unlock[] = {rd(OUT), rd(OUT + 4), rd(OUT + 8), rd(OUT + 12)};
    assert(unlock[1] == 64);
    for (unsigned i = 0; i < 32; ++i) d2r_store16(mem, unlock[0] + i * 2, 8192, 0);
    assert(!com(buffer, 19, unlock, 4));
    uint32_t play[] = {0, 0, 1}; assert(!com(buffer, 12, play, 3));
    /* Keep live COM/PCM until after output close and guest join. */
}
typedef struct output {
    d2r_dsound_output_render_fn render;
    void *render_user;
    int opens, starts, closes, fail_open, fail_start, require_guest_done;
    int threaded, expect_silence;
    pthread_t thread;
    atomic_int stop;
} output;
static void *render_thread(void *arg) {
    output *o = arg; float samples[32];
    while (!atomic_load(&o->stop)) {
        o->render(o->render_user, samples, 16);
        atomic_fetch_add(&callbacks, 1); SDL_Delay(1);
    }
    return NULL;
}
static void *open_output(void *user, d2r_dsound_output_render_fn render, void *render_user) {
    output *o = user; assert(pthread_equal(main_thread, pthread_self()));
    ++o->opens; o->render = render; o->render_user = render_user;
    return o->fail_open ? NULL : o;
}
static int start_output(void *user, void *stream) {
    output *o = user; assert(stream == o); ++o->starts;
    if (o->threaded) assert(!pthread_create(&o->thread, NULL, render_thread, o));
    return o->fail_start ? -1 : 0;
}
static void close_output(void *user, void *stream) {
    output *o = user; assert(stream == o && pthread_equal(main_thread, pthread_self()));
    if (o->require_guest_done) assert(atomic_load(&guest_done));
    assert(!d2r_mem_is_free(mem, D2R_DSOUND_REGION, 4096));
    if (o->threaded) { atomic_store(&o->stop, 1); assert(!pthread_join(o->thread, NULL)); }
    float samples[32]; o->render(o->render_user, samples, 16);
    if (o->expect_silence)
        for (unsigned i = 0; i < 32; ++i) assert(samples[i] == 0.0f);
    ++o->closes;
}
static const d2r_dsound_output_hooks hooks = {open_output, start_output, close_output};
static void sound(output *o, int audible) {
    float samples[32]; o->render(o->render_user, samples, 16);
    for (unsigned i = 0; i < 32; ++i)
        assert(audible ? samples[i] > 0.1f : samples[i] == 0.0f);
}
static int guest(d2r_apple_session *s, void *user) {
    output *o = user;
    assert(!d2r_apple_session_open_audio(s, &hooks, o));
    Uint64 end = SDL_GetTicks() + 5000;
    while (!atomic_load(&release_guest)) { assert(SDL_GetTicks() < end); SDL_Delay(1); }
    atomic_store(&guest_done, 1);
    return 31;
}
static int create(void *u, uint32_t w, uint32_t h) { (void)u; (void)w; (void)h; return 1; }
static void destroy(void *u, int h) { (void)u; (void)h; }
static void palette(void *u, const d2r_palette *p) { (void)u; (void)p; }
static void upload(void *u, int h, const uint32_t *p, uint32_t pitch, const d2r_rect *r) {
    (void)u; (void)h; (void)p; (void)pitch; (void)r;
}
static void wait_join(d2r_apple_session *s) {
    int result = 0, joined; Uint64 end = SDL_GetTicks() + 5000;
    while (!(joined = d2r_apple_session_try_join(s, &result))) {
        assert(SDL_GetTicks() < end); SDL_Delay(1);
    }
    assert(joined == 1 && result == 31);
}
#ifdef D2R_TEST_BINDING_AUDIO
static int fail_unmap, unmaps;
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n) {
    if (a == D2R_DSOUND_REGION) {
        ++unmaps;
        if (fail_unmap) return -1;
    }
    return __real_d2r_mem_unmap(m, a, n);
}
typedef struct binding_owner {
    d2r_game_audio_binding *binding;
    int retires, fences, fence_ready, fail_retire;
} binding_owner;
static d2r_apple_completion_status producer_fence(d2r_apple_session *s, void *u) {
    binding_owner *b = u; (void)s; ++b->fences;
    return b->fence_ready ? D2R_APPLE_COMPLETION_READY : D2R_APPLE_COMPLETION_PENDING;
}
static d2r_apple_completion_status retire_binding(d2r_apple_session *s, void *u) {
    binding_owner *b = u; ++b->retires;
    assert(!d2r_apple_session_destroy(s));
    assert(d2r_apple_session_try_join(s, NULL) == -1);
    assert(!d2r_apple_session_open_audio(s, &hooks, NULL));
    if (b->fail_retire) { b->fail_retire = 0; return D2R_APPLE_COMPLETION_FAILED; }
    int rc = d2r_game_audio_try_close(&b->binding);
    return rc == 1 ? D2R_APPLE_COMPLETION_READY : rc == 0 ?
        D2R_APPLE_COMPLETION_PENDING : D2R_APPLE_COMPLETION_FAILED;
}
static void binding_audio_checks(const d2r_video_backend *dst,
                                 d2r_apple_user32_input *input) {
    /* Started, never started, and failed start all retain pending ownership. */
    for (int mode = 0; mode < 3; ++mode) {
        binding_owner b = {0};
        b.binding = d2r_game_audio_init(mem, D2R_DSOUND_MIX); assert(b.binding);
        assert(!d2r_game_audio_register(b.binding, D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED));
        make_sound();
        d2r_apple_lifecycle *gate = d2r_apple_lifecycle_create(NULL, NULL); assert(gate);
        d2r_apple_session *s = d2r_apple_session_create(dst, 1, gate, input); assert(s);
        output o = {0};
        assert(!d2r_apple_session_borrow_audio(s, NULL, &b));
        d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_BACKGROUND, 1);
        assert(d2r_apple_session_borrow_audio(s, retire_binding, &b));
        assert(!d2r_apple_session_borrow_audio(s, retire_binding, &b));
        assert(!d2r_apple_session_open_audio(s, &hooks, &o));
        assert(!d2r_game_audio_attach(b.binding, &hooks, &o)); sound(&o, 0);
        d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_BACKGROUND, 0);
        assert(!d2r_apple_session_pump(s, 0)); sound(&o, 1);
        assert(!d2r_apple_session_destroy(s) && !b.retires && !o.closes);
        d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
        d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL); assert(host);
        if (mode == 0) {
            atomic_store(&guest_done, 0); atomic_store(&release_guest, 0);
            o.require_guest_done = 1;
            assert(d2r_apple_session_set_completion_fence(s, producer_fence, &b));
            assert(d2r_apple_session_start(s, host, guest, &o));
            assert(!d2r_apple_session_try_join(s, NULL) && !b.retires);
            atomic_store(&release_guest, 1);
            Uint64 end = SDL_GetTicks() + 5000;
            while (!b.fences) {
                assert(!d2r_apple_session_try_join(s, NULL));
                assert(SDL_GetTicks() < end); SDL_Delay(1);
            }
            assert(input->host == host && !o.closes && !b.retires);
            b.fence_ready = 1;
        } else if (mode == 2) {
            assert(!d2r_apple_session_start(s, NULL, guest, &o));
            assert(!d2r_apple_session_start(s, host, guest, &o));
            assert(!o.closes); /* rollback belongs to binding owner */
        }
        int result = 1234;
        b.fail_retire = 1;
        assert(d2r_apple_session_try_join(s, &result) == -2 && result == 1234);
        assert(!o.closes && !d2r_apple_session_destroy(s));
        int fences = b.fences;
        fail_unmap = 1; unmaps = 0;
        for (int retry = 0; retry < 2; ++retry) {
            assert(!d2r_apple_session_try_join(s, &result) && result == 1234);
            assert(b.binding && o.closes == 1 && unmaps == retry + 1);
            assert(!d2r_apple_session_destroy(s));
            assert(!d2r_game_audio_init(mem, D2R_DSOUND_MIX));
            assert(!d2r_apple_session_pump(s, 0));
            if (mode == 0) assert(input->host == host);
        }
        fail_unmap = 0;
        assert(d2r_apple_session_try_join(s, &result) == 1);
        assert(mode != 0 || result == 31);
        assert(!b.binding && !input->host && o.closes == 1 && b.fences == fences);
        assert(d2r_mem_is_free(mem, D2R_DSOUND_REGION, 4096));
        int retires = b.retires;
        assert(d2r_apple_session_try_join(s, NULL) == 1 && retires == b.retires);
        assert(!d2r_apple_session_open_audio(s, &hooks, &o));
        assert(d2r_apple_session_destroy(s) && o.closes == 1);
        d2r_u32_host_destroy(host); d2r_apple_lifecycle_destroy(gate);
    }
    puts("apple binding audio: PASS (producer fence, failed/pending retirement, exact-once close, refused destroy, unstarted/failed start)");
}
#endif
int main(void) {
    assert(SDL_Init(0)); main_thread = pthread_self();
    mem = d2r_mem_reserve(); assert(mem);
    assert(!d2r_mem_map(mem, DATA, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    uint32_t count; const d2r_target *targets = d2r_dsound_targets(&count);
    d2r_dispatch_init(mem, targets, count); assert(!d2r_thread_setup_main(&cpu, mem));
    d2r_video_backend dst = {"unused", NULL, create, destroy, palette, upload, destroy};
    d2r_apple_controls controls; d2r_apple_user32_input input;
    d2r_apple_user32_input_init(&input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *gate = d2r_apple_lifecycle_create(NULL, NULL); assert(gate);
    d2r_apple_session *s = d2r_apple_session_create(&dst, 1, gate, &input); assert(s);
    output o = {0};
    assert(!d2r_apple_session_open_audio(s, &hooks, &o) && !o.opens);
    assert(!d2r_dsound_init(mem, D2R_DSOUND_MIX)); make_sound();
    assert(!d2r_apple_session_open_audio(s, NULL, &o));
    o.fail_open = 1; assert(!d2r_apple_session_open_audio(s, &hooks, &o));
    assert(o.opens == 1 && !o.starts && !o.closes);
    o.fail_open = 0; o.fail_start = 1; o.threaded = 1;
    assert(!d2r_apple_session_open_audio(s, &hooks, &o));
    assert(o.starts == 1 && o.closes == 1); /* failed start joins callbacks */
    o.threaded = 0; o.fail_start = 0;
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_BACKGROUND, 1);
    assert(d2r_apple_session_open_audio(s, &hooks, &o)); sound(&o, 0);
    assert(!d2r_apple_session_open_audio(s, &hooks, &o));
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_AUDIO, 1);
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_BACKGROUND, 0);
    assert(!d2r_apple_session_pump(s, 0)); sound(&o, 0);
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_AUDIO, 0);
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_IMPORT, 1);
    assert(!d2r_apple_session_pump(s, 0)); sound(&o, 0);
    d2r_apple_lifecycle_pause(gate, D2R_APPLE_PAUSE_IMPORT, 0);
    assert(!d2r_apple_session_pump(s, 0)); sound(&o, 1);
    assert(!d2r_apple_session_start(s, NULL, guest, &o));
    assert(!input.host && o.closes == 2); /* input failure rolls back output */
    assert(d2r_apple_session_open_audio(s, &hooks, &o));
#ifdef D2R_TEST_PTHREAD_WRAP
    d2r_u32_host_config fail_cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    d2r_u32_host *fail_host = d2r_u32_host_create(&fail_cfg, NULL); assert(fail_host);
    fail_thread = 1;
    assert(!d2r_apple_session_start(s, fail_host, guest, &o));
    assert(!input.host && o.closes == 3);
    d2r_u32_host_destroy(fail_host);
    assert(d2r_apple_session_open_audio(s, &hooks, &o));
    int before_destroy = o.closes;
#else
    int before_destroy = o.closes;
#endif
    assert(d2r_apple_session_destroy(s) && o.closes == before_destroy + 1);
    d2r_apple_lifecycle_destroy(gate);
    for (int stop = 0; stop < 2; ++stop) {
        gate = d2r_apple_lifecycle_create(NULL, NULL); assert(gate);
        s = d2r_apple_session_create(&dst, 1, gate, &input); assert(s);
        o = (output){.threaded = 1, .require_guest_done = 1};
        atomic_store(&guest_done, 0); atomic_store(&release_guest, 0); atomic_store(&callbacks, 0);
        assert(d2r_apple_session_open_audio(s, &hooks, &o));
        d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
        d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL); assert(host);
        assert(d2r_apple_session_start(s, host, guest, &o));
        Uint64 end = SDL_GetTicks() + 5000;
        while (!atomic_load(&callbacks)) { assert(SDL_GetTicks() < end); SDL_Delay(1); }
        if (stop) { o.expect_silence = 1; assert(d2r_apple_session_stop(s)); }
        assert(!d2r_apple_session_try_join(s, NULL) && !o.closes);
        assert(!d2r_apple_session_destroy(s));
        atomic_store(&release_guest, 1); wait_join(s);
        assert(o.closes == 1 && !input.host);
        int calls = atomic_load(&callbacks); SDL_Delay(5); assert(atomic_load(&callbacks) == calls);
        assert(d2r_apple_session_try_join(s, NULL) == 1 && o.closes == 1);
        assert(d2r_apple_session_destroy(s)); d2r_u32_host_destroy(host);
        d2r_apple_lifecycle_destroy(gate);
    }
    /* Published SDL wrappers with dummy output and the same session lifetime. */
    assert(!d2r_sdl_audio_init());
    gate = d2r_apple_lifecycle_create(NULL, NULL);
    s = d2r_apple_session_create(&dst, 1, gate, &input); assert(s);
    assert(d2r_apple_session_open_audio(s, d2r_apple_audio_sdl_hooks(), NULL));
    SDL_Delay(30); assert(d2r_apple_session_stop(s));
    assert(d2r_apple_session_try_join(s, NULL) == 1);
    assert(d2r_apple_session_destroy(s)); d2r_apple_lifecycle_destroy(gate);
    d2r_dsound_shutdown(); /* only after guest and all output callbacks joined */
    assert(d2r_mem_is_free(mem, D2R_DSOUND_REGION, 4096));
#ifdef D2R_TEST_BINDING_AUDIO
    binding_audio_checks(&dst, &input);
#endif
    d2r_sdl_audio_quit(); d2r_teb_install(NULL); d2r_dispatch_shutdown(); d2r_mem_destroy(mem); SDL_Quit();
    puts("apple session audio: PASS (rollback, pause OR, guest-before-output join, natural/stop/abandon, SDL dummy)");
    return 0;
}
