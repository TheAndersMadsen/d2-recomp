/* Authored PCM and barrier instrumentation around real SDL dummy/session hooks.
 * No physical-output, guest-import ABI, or Apple-device acceptance. */
#define _POSIX_C_SOURCE 200809L
#include "apple_session.h"
#include "apple_audio.h"
#include "sdl_audio.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sched.h>
#include <math.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); _Exit(1); } } while (0)
#define DATA 0x10000000u
#define OUT (DATA + 256u)
static d2r_memory *mem;
static d2r_cpu cpu;


static uint32_t rd(uint32_t a) { return d2r_load32(mem, a, 0); }
static void wr(uint32_t a, uint32_t v) { d2r_store32(mem, a, v, 0); }
static uint32_t invoke(uint32_t target, const uint32_t *args, unsigned n) {
    uint32_t esp = D2R_MAIN_ESP - 4 * (n + 1);
    wr(esp, 0x00401000u);
    for (unsigned i = 0; i < n; ++i) wr(esp + 4 + 4 * i, args[i]);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp);
    d2r_dispatch(&cpu, target, 0x00401000u);
    CHECK(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    return (uint32_t)d2r_reg_get(&cpu, D2R_REG_EAX, 4);
}
static uint32_t com(uint32_t object, unsigned slot, const uint32_t *args, unsigned n) {
    uint32_t all[8] = {object};
    if (n) memcpy(all + 1, args, n * sizeof *args);
    return invoke(rd(rd(object) + 4 * slot), all, n + 1);
}
static void make_sound(void) {
    uint32_t create[] = {0, OUT, 0};
    CHECK(!invoke(D2R_DSOUND_CREATE_VA, create, 3));
    uint32_t device = rd(OUT);
    wr(DATA, 20); wr(DATA + 4, 0xe0); wr(DATA + 8, 64);
    wr(DATA + 16, DATA + 64);
    d2r_store16(mem, DATA + 64, 1, 0); d2r_store16(mem, DATA + 66, 1, 0);
    wr(DATA + 68, 48000); wr(DATA + 72, 96000);
    d2r_store16(mem, DATA + 76, 2, 0); d2r_store16(mem, DATA + 78, 16, 0);
    uint32_t desc[] = {DATA, OUT, 0};
    CHECK(!com(device, 3, desc, 3));
    uint32_t buffer = rd(OUT);
    uint32_t lock[] = {0, 64, OUT, OUT + 4, OUT + 8, OUT + 12, 0};
    CHECK(!com(buffer, 11, lock, 7));
    uint32_t unlock[] = {rd(OUT), rd(OUT + 4), rd(OUT + 8), rd(OUT + 12)};
    CHECK(unlock[1] == 64);
    for (unsigned i = 0; i < 32; ++i) d2r_store16(mem, unlock[0] + i * 2, 8192, 0);
    CHECK(!com(buffer, 19, unlock, 4));
    uint32_t play[] = {0, 0, 1}; CHECK(!com(buffer, 12, play, 3));
    /* Keep live COM/PCM until after output close and guest join. */
}
typedef struct probe {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    d2r_dsound_output_render_fn render;
    void *render_user;
    pthread_t owner;
    int held, closing, release_guest, guest_done, stopped, skip_close;
    unsigned opens, starts, closes;
    atomic_uint entered, exited, active;
    atomic_int arena_alive, closed;
} probe;
static void lock(probe *p) { CHECK(!pthread_mutex_lock(&p->lock)); }
static void unlock(probe *p) { CHECK(!pthread_mutex_unlock(&p->lock)); }
static void signal_change(probe *p) { CHECK(!pthread_cond_broadcast(&p->changed)); }
static void wait_flag(probe *p, const int *flag) {
    struct timespec end;
    CHECK(!clock_gettime(CLOCK_REALTIME, &end)); end.tv_sec += 5;
    while (!*flag) CHECK(!pthread_cond_timedwait(&p->changed, &p->lock, &end));
}
static void samples(probe *p, float *out, uint32_t frames, int silent) {
    CHECK(atomic_load(&p->arena_alive) && !atomic_load(&p->closed));
    CHECK(d2r_mem_is_mapped(mem, D2R_DSOUND_REGION, 4096));
    CHECK(rd(DATA + 512) == 0xabcdef01);
    p->render(p->render_user, out, frames);
    for (uint32_t i = 0; i < frames * 2; ++i)
        CHECK(isfinite(out[i]) && fabsf(out[i] - (silent ? 0.0f : 0.25f)) < 0.000001f);
}
static void gated_render(void *user, float *out, uint32_t frames) {
    probe *p = user;
    CHECK(!pthread_equal(p->owner, pthread_self()));
    CHECK(atomic_load(&p->arena_alive) && !atomic_load(&p->closed));
    atomic_fetch_add(&p->active, 1);
    unsigned ordinal = atomic_fetch_add(&p->entered, 1);
    if (!ordinal) {
        samples(p, out, frames, 0);
        lock(p); p->held = 1; signal_change(p);
        wait_flag(p, &p->closing);
        CHECK(p->guest_done);
        unlock(p);
    }
    /* The held callback renders again AFTER stop/guest join started closing.
     * Stop must yield silence; natural completion retains the authored PCM. */
    samples(p, out, frames, p->stopped);
    atomic_fetch_add(&p->exited, 1);
    atomic_fetch_sub(&p->active, 1);
}
static void *open_output(void *user, d2r_dsound_output_render_fn fn, void *ctx) {
    probe *p = user; ++p->opens; p->render = fn; p->render_user = ctx;
    return d2r_apple_audio_sdl_hooks()->open(NULL, gated_render, p);
}
static int start_output(void *user, void *stream) {
    probe *p = user; ++p->starts;
    return d2r_apple_audio_sdl_hooks()->start(NULL, stream);
}
static void close_output(void *user, void *stream) {
    probe *p = user;
    CHECK(pthread_equal(p->owner, pthread_self()));
    CHECK(++p->closes == 1);
    lock(p);
    CHECK(p->held && p->guest_done && !p->closing);
    CHECK(atomic_load(&p->active) == 1 && atomic_load(&p->arena_alive));
    if (!p->skip_close) { p->closing = 1; signal_change(p); }
    unlock(p);
    if (!p->skip_close) d2r_apple_audio_sdl_hooks()->close(NULL, stream);
    CHECK(atomic_load(&p->active) == 0);
    CHECK(atomic_load(&p->entered) == atomic_load(&p->exited));
    atomic_store(&p->closed, 1);
}
static const d2r_dsound_output_hooks hooks = {open_output, start_output, close_output};
static int guest(d2r_apple_session *session, void *user) {
    probe *p = user; (void)session;
    lock(p); wait_flag(p, &p->release_guest);
    p->guest_done = 1; signal_change(p); unlock(p);
    return 31;
}
static int create(void *u, uint32_t w, uint32_t h) { (void)u; (void)w; (void)h; return 1; }
static void destroy(void *u, int h) { (void)u; (void)h; }
static void palette(void *u, const d2r_palette *p) { (void)u; (void)p; }
static void upload(void *u, int h, const uint32_t *p, uint32_t pitch, const d2r_rect *r) {
    (void)u; (void)h; (void)p; (void)pitch; (void)r;
}
static void run_case(int stop, int skip_close) {
    probe p = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER,
               .owner = pthread_self(), .stopped = stop, .skip_close = skip_close};
    atomic_init(&p.entered, 0); atomic_init(&p.exited, 0); atomic_init(&p.active, 0);
    atomic_init(&p.arena_alive, 1); atomic_init(&p.closed, 0);
    mem = d2r_mem_reserve(); CHECK(mem);
    CHECK(!d2r_mem_map(mem, DATA, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    wr(DATA + 512, 0xabcdef01);
    uint32_t count; const d2r_target *targets = d2r_dsound_targets(&count);
    d2r_dispatch_init(mem, targets, count); CHECK(!d2r_thread_setup_main(&cpu, mem));
    CHECK(!d2r_dsound_init(mem, D2R_DSOUND_MIX)); make_sound();
    d2r_video_backend dst = {"unused", NULL, create, destroy, palette, upload, destroy};
    d2r_apple_controls controls; d2r_apple_user32_input input;
    d2r_apple_user32_input_init(&input, &controls, NULL, NULL, NULL);
    d2r_apple_lifecycle *gate = d2r_apple_lifecycle_create(NULL, NULL); CHECK(gate);
    d2r_apple_session *s = d2r_apple_session_create(&dst, 1, gate, &input); CHECK(s);
    d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL); CHECK(host);
    CHECK(d2r_apple_session_open_audio(s, &hooks, &p));
    CHECK(!d2r_apple_session_open_audio(s, &hooks, &p));
    CHECK(d2r_apple_session_start(s, host, guest, &p));
    lock(&p); wait_flag(&p, &p.held); unlock(&p);
    if (stop) CHECK(d2r_apple_session_stop(s));
    CHECK(!d2r_apple_session_try_join(s, NULL));
    CHECK(!d2r_apple_session_destroy(s));
    CHECK(p.closes == 0 && atomic_load(&p.active) == 1);
    lock(&p); p.release_guest = 1; signal_change(&p); unlock(&p);
    Uint64 deadline = SDL_GetTicks() + 5000;
    int result = 0, joined;
    while (!(joined = d2r_apple_session_poll_completion(s, &result))) {
        CHECK(SDL_GetTicks() < deadline); sched_yield();
    }
    CHECK(joined == 1 && result == 31 && !input.host);
    CHECK(p.opens == 1 && p.starts == 1 && p.closes == 1);
    CHECK(atomic_load(&p.closed) && !atomic_load(&p.active));
    unsigned calls = atomic_load(&p.entered); CHECK(calls >= 1);
    CHECK(d2r_apple_session_poll_completion(s, &result) == 1 && result == 31);
    CHECK(d2r_apple_session_try_join(s, NULL) == 1);
    CHECK(d2r_apple_session_destroy(s));
    d2r_u32_host_destroy(host); d2r_apple_lifecycle_destroy(gate);
    d2r_dsound_output_close(); d2r_dsound_shutdown();
    CHECK(p.closes == 1 && d2r_mem_is_free(mem, D2R_DSOUND_REGION, 4096));
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); memset(&cpu, 0, sizeof cpu);
    atomic_store(&p.arena_alive, 0);
    CHECK(!d2r_mem_destroy(mem)); mem = NULL;
    /* Stream destruction is the callback-join fence. No sleep-based claim. */
    CHECK(calls == atomic_load(&p.entered) && calls == atomic_load(&p.exited));
    CHECK(!pthread_cond_destroy(&p.changed)); CHECK(!pthread_mutex_destroy(&p.lock));
    printf("audio async: %s PASS held callback, guest join, close once, arena last\n",
           stop ? "stop" : "natural");
}
int main(int argc, char **argv) {
    int negative = argc == 2 && !strcmp(argv[1], "--skip-close");
    CHECK(argc == 1 || negative);
    CHECK(!setenv("SDL_AUDIO_DRIVER", "dummy", 1));
    CHECK(SDL_Init(0)); CHECK(!d2r_sdl_audio_init());
    CHECK(SDL_GetCurrentAudioDriver() && !strcmp(SDL_GetCurrentAudioDriver(), "dummy"));
    run_case(1, negative); run_case(0, 0);
    d2r_sdl_audio_quit(); SDL_Quit();
    puts("audio async lifecycle: PASS SDL dummy / real COM PCM / session teardown");
    return 0;
}
