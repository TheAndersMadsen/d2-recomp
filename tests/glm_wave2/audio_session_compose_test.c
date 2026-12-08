/* tests/glm_wave2/audio_session_compose_test.c — guest-to-speaker-shaped
 * composition, dummy sink (wave 44 glm2-audio-session-compose).
 *
 * Composes the three landed audio lanes in one process, end to end:
 *
 *   guest buffer -> COM/DSOUND adapter chain -> mixer -> SDL3 dummy
 *   callback -> null sink
 *
 *   - wave-31 session shape (tests/astra_wave31/audio_async_lifecycle_test.c,
 *     docs/fleet/AUDIO_ASYNC_LIFECYCLE.md): synthetic PCM is authored INTO
 *     GUEST MEMORY and pushed through the real DirectSound COM path with
 *     real dispatch — DirectSoundCreate -> CreateSoundBuffer -> Lock ->
 *     guest writes -> Unlock -> Play — the exact vtable/stack shape the
 *     guest uses. Nothing is stubbed; d2r_dsound_targets() executes the
 *     adapter methods. The wave-31 open/start/close output-ownership
 *     contract is driven through d2r_dsound_output_open().
 *   - wave-44 SDL bridge pull (tests/glm_wave2/audio_sdl_bridge_test.c,
 *     docs/fleet/AUDIO_SDL_BRIDGE.md): SDL_AUDIO_DRIVER=dummy; the adapter's
 *     render callback is invoked ONLY by SDL's audio thread (single
 *     consumer); the test wraps it exactly the way the wave-31 lane wraps
 *     d2r_apple_audio_sdl_hooks() and accumulates drained bytes, read only
 *     after the close fence (SDL_DestroyAudioStream joins the audio thread).
 *   - analytic FNV oracle (no frozen constants): the adapter mixes at
 *     1:1 rate (48000 Hz buffers, d2r_dsound_adapters.c prepare(): step ==
 *     1<<32, linear-interp frac == 0) and the mixer (mixer.c voice_frame())
 *     converts s16 -> float by *(1.0f/32768.0f) with unity gains
 *     (volume/pan/master all exactly 1.0f at 0 cdb, mono duplicated at
 *     unity). So every drained frame must equal, bit-exact,
 *     (float)authored_s16 * (1.0f/32768.0f) in both channels. The test
 *     computes that reference from the authored input and compares bytes
 *     and FNV-1a.
 *
 * Scenarios (one process, one adapter lifetime, cumulative drain counter):
 *   1. drain-before-play negative: buffer loaded through Lock/Unlock but
 *      never played -> every drained byte is exact 0.0f; status 0; cursors
 *      0. (No bytes for you before Play.)
 *   2. compose + pins: mono 4090? no — 4096-frame buffer played, drained by
 *      SDL: bit-exact memcmp + FNV against the analytic oracle over the
 *      whole 4096-frame body; the first post-open pull already carries
 *      audio (deterministic prefix, pos advances only inside render);
 *      natural completion -> status 0, play/write cursors reset to 0
 *      (async-lifecycle contract); double Stop idempotent after finish.
 *   3. explicit stop mid-drain: stereo 8192-frame buffer; play cursor
 *      advances with drained frames; Stop -> status 0, cursor frozen across
 *      8k+ further drained (silence) frames with the device still open;
 *      double Stop idempotent; after the fence the audio prefix matches the
 *      oracle bit-exact and everything after the last audio frame is exact
 *      silence, pinned by FNV over the 2048-frame tail window.
 *
 * Determinism: SDL's audio thread is the only renderer; the published
 * accumulator is contiguous and read only after the join fence. COM
 * status/cursor reads are serialized by the adapter mutex (documented
 * thread-safe against render). All waits are frame-count bounded with a
 * 5 s deadline; alarm(60) bounds the process.
 *
 * Link set (shipped sources only — the wave-31 audio lane's runtime set
 * minus the apple-session objects this lane does not exercise):
 *
 *   tests/glm_wave2/audio_session_compose_test.c
 *   runtime/src/dsound_adapters.c runtime/src/mixer.c runtime/src/winshim.c
 *   runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c
 *   runtime/src/address_space.c runtime/src/user32shim.c
 *   runtime/src/palette.c platform/apple/apple_audio.c
 *   platform/host/sdl_audio.c
 *
 * Reproduce (repository root, unique output dir per run; needs SDL3 dev
 * files, present on this host as sdl3 3.4.16):
 *
 *   out=$(mktemp -d build/glm2-audio-session-compose/run-XXXXXXXX)
 *   mkdir -p "$out"
 *   srcs="tests/glm_wave2/audio_session_compose_test.c \
 *         runtime/src/dsound_adapters.c runtime/src/mixer.c \
 *         runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *         runtime/src/pe_image.c runtime/src/address_space.c \
 *         runtime/src/user32shim.c runtime/src/palette.c \
 *         platform/apple/apple_audio.c platform/host/sdl_audio.c"
 *   for cc in gcc clang; do
 *     $cc -std=c11 -O0 -g -Wall -Wextra -Werror -ffp-contract=off \
 *         -Iruntime/include -Iplatform/host -Iplatform/apple \
 *         $(pkg-config --cflags sdl3) -o "$out/$cc" $srcs \
 *         $(pkg-config --libs sdl3) -pthread -lm
 *     timeout 60s "$out/$cc"
 *   done
 *
 * Honesty: the SDL3 dummy driver pulls to a null sink — real callback
 * pulls with real pacing, but nothing reaches a speaker and no audio
 * device is claimed. Device output remains the Apple shell's job
 * (d2r_apple_session_open_audio, AUDIO_ACTIVATION_CONTRACT.md). The
 * apple_session worker itself is NOT exercised here (that composition is
 * wave-31's); this lane uses the adapter's output-ownership primitive the
 * session drives. No DLL export evidence, no boot, no gameplay.
 *
 * `--print-hashes` prints the drain FNVs instead of only asserting them
 * (they are input-relative: hash(authored bytes through documented
 * semantics) computed in-run; there are no frozen constants to regenerate).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <stdatomic.h>

#include "d2r/dsound_adapters.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "apple_audio.h"
#include "sdl_audio.h"

/* ---- check harness (bridge style: count, continue, report) ------------- */
static int g_checks, g_failures, g_print;

#define CHECK(cond)                                                          \
    do {                                                                     \
        g_checks++;                                                          \
        if (!(cond)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)
#define CHECK_EQ(got, want)                                                  \
    do {                                                                     \
        uint32_t g_ = (uint32_t)(got), w_ = (uint32_t)(want);                \
        if (g_ != w_) {                                                      \
            printf("FAIL %s:%d: %s = %u, want %u\n",                         \
                   __FILE__, __LINE__, #got, g_, w_);                        \
            g_failures++;                                                    \
        }                                                                    \
        g_checks++;                                                          \
    } while (0)

/* 32-bit FNV-1a, same shape as the shipped test oracles. */
static uint32_t fnv1a(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

static void check_hash(const char *what, uint32_t got, uint32_t want)
{
    if (g_print)
        printf("hash %-20s %08x\n", what, got);
    CHECK_EQ(got, want);
}

/* ---- authored guest PCM (synthetic; identical every run/platform) ----- */
static uint32_t lcg_state = 0x0ddba11u;
static uint32_t lcg(void)
{
    lcg_state = lcg_state * 1103515245u + 12345u;
    return lcg_state >> 8;
}

#define A_FRAMES 4096u                          /* mono scenario buffer     */
#define B_FRAMES 8192u                          /* stereo scenario buffer   */
#define RATE     48000u                         /* 1:1, no resample         */
#define TAIL     2048u                          /* pinned silence tail      */

static int16_t a_iv[A_FRAMES];
static int16_t b_iv[B_FRAMES * 2];
static float exp_a[A_FRAMES * 2];               /* analytic oracle          */
static float exp_b[B_FRAMES * 2];
static float zeros[TAIL * 2];                   /* exact-silence reference  */

static void author_samples(void)
{
    uint32_t i;
    for (i = 0; i < A_FRAMES; i++) {
        uint32_t v = i == 0 ? 8192u : lcg() % 6000u;
        a_iv[i] = (int16_t)(v - 3000u);         /* -3000 .. 2999           */
    }
    for (i = 0; i < B_FRAMES; i++) {
        uint32_t l = i == 0 ? 3000u : lcg() % 4000u;
        uint32_t r = (l * 3u + i * 7u) % 5000u;
        b_iv[2 * i] = (int16_t)(l - 2000u);     /* -2000 .. 1999           */
        b_iv[2 * i + 1] = (int16_t)(r - 2500u); /* -2500 .. 2499           */
    }
    /* Documented semantics: adapter mixes 1:1, mixer converts
     * s16 -> float *(1/32768), unity gains, mono duplicated. */
    for (i = 0; i < A_FRAMES; i++) {
        float v = (float)a_iv[i] * (1.0f / 32768.0f);
        exp_a[2 * i] = v;
        exp_a[2 * i + 1] = v;
    }
    for (i = 0; i < B_FRAMES; i++) {
        exp_b[2 * i] = (float)b_iv[2 * i] * (1.0f / 32768.0f);
        exp_b[2 * i + 1] = (float)b_iv[2 * i + 1] * (1.0f / 32768.0f);
    }
}

/* ---- guest arena + dispatch (wave-31 shapes, verbatim mechanics) ------ */
#define DATA 0x10000000u
#define DESC (DATA + 0u)                        /* DSBUFFERDESC (20 bytes)  */
#define FMT  (DATA + 64u)                       /* WAVEFORMATEX             */
#define OUT  (DATA + 256u)                      /* out-param scratch        */
#define SENT (DATA + 512u)                      /* arena-alive sentinel     */
#define SENTINEL 0xabcdef01u

static d2r_memory *mem;
static d2r_cpu cpu;

static uint32_t rd(uint32_t a) { return d2r_load32(mem, a, 0); }
static void wr(uint32_t a, uint32_t v) { d2r_store32(mem, a, v, 0); }

static uint32_t invoke(uint32_t target, const uint32_t *args, unsigned n)
{
    uint32_t esp = D2R_MAIN_ESP - 4 * (n + 1);
    unsigned i;
    wr(esp, 0x00401000u);
    for (i = 0; i < n; ++i) wr(esp + 4 + 4 * i, args[i]);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp);
    d2r_dispatch(&cpu, target, 0x00401000u);
    CHECK(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    return (uint32_t)d2r_reg_get(&cpu, D2R_REG_EAX, 4);
}

static uint32_t com(uint32_t object, unsigned slot, const uint32_t *args,
                    unsigned n)
{
    uint32_t all[8] = {object};
    if (n) memcpy(all + 1, args, n * sizeof *args);
    return invoke(rd(rd(object) + 4 * slot), all, n + 1);
}

/* Guest-shaped buffer birth: DirectSoundCreate -> CreateSoundBuffer ->
 * Lock -> write PCM into the locked guest span -> Unlock. Returns the
 * guest buffer object. Play is the caller's decision. */
static uint32_t guest_create_buffer(uint16_t channels, uint32_t rate,
                                    uint32_t frames, const int16_t *iv)
{
    uint32_t align = (uint32_t)channels * 2u, bytes = frames * align;
    uint32_t dev, buf, p1, n1, p2, n2, i;
    uint32_t create[] = {0, OUT, 0};
    uint32_t desc[] = {DESC, OUT, 0};
    uint32_t lock[] = {0, bytes, OUT, OUT + 4, OUT + 8, OUT + 12, 0};
    uint32_t unlock[4];

    wr(DESC, 20);                               /* dwSize                   */
    wr(DESC + 4, 0xe0);                         /* VOLUME|PAN|FREQUENCY     */
    wr(DESC + 8, bytes);
    wr(DESC + 12, 0);
    wr(DESC + 16, FMT);
    d2r_store16(mem, FMT, 1, 0);                /* WAVE_FORMAT_PCM          */
    d2r_store16(mem, FMT + 2, channels, 0);
    wr(FMT + 4, rate);
    wr(FMT + 8, rate * align);
    d2r_store16(mem, FMT + 12, align, 0);
    d2r_store16(mem, FMT + 14, 16, 0);

    CHECK_EQ(invoke(D2R_DSOUND_CREATE_VA, create, 3), 0);
    dev = rd(OUT);
    CHECK(dev != 0);
    if (dev == 0) return 0;
    CHECK_EQ(com(dev, 3, desc, 3), 0);          /* CreateSoundBuffer        */
    buf = rd(OUT);
    CHECK(buf != 0 && buf != dev);
    if (buf == 0) return 0;
    CHECK_EQ(com(buf, 11, lock, 7), 0);         /* Lock                     */
    p1 = rd(OUT); n1 = rd(OUT + 4); p2 = rd(OUT + 8); n2 = rd(OUT + 12);
    CHECK(p1 != 0 && n1 == bytes && p2 == 0 && n2 == 0);
    if (!p1 || n1 != bytes) return 0;
    for (i = 0; i < frames * (uint32_t)channels; i++)
        d2r_store16(mem, p1 + 2 * i, (uint16_t)iv[i], 0);
    unlock[0] = p1; unlock[1] = n1; unlock[2] = p2; unlock[3] = n2;
    CHECK_EQ(com(buf, 19, unlock, 4), 0);       /* Unlock: becomes audible  */
    return buf;
}

static void guest_play(uint32_t buf, int loop)
{
    uint32_t a[] = {0, 0, (uint32_t)(loop != 0)};
    CHECK_EQ(com(buf, 12, a, 3), 0);
}
static void guest_stop(uint32_t buf)
{
    CHECK_EQ(com(buf, 18, NULL, 0), 0);         /* Stop; idempotent         */
}
static uint32_t guest_status(uint32_t buf)
{
    uint32_t a[] = {OUT};
    CHECK_EQ(com(buf, 9, a, 1), 0);             /* GetStatus                */
    return rd(OUT);
}
static void guest_position(uint32_t buf, uint32_t *play, uint32_t *write)
{
    uint32_t a[] = {OUT, OUT + 4};
    CHECK_EQ(com(buf, 4, a, 2), 0);             /* GetCurrentPosition       */
    *play = rd(OUT);
    *write = rd(OUT + 4);
}
static void guest_setvolume(uint32_t buf, int32_t v)
{
    uint32_t a[] = {(uint32_t)v};
    CHECK_EQ(com(buf, 15, a, 1), 0);
}
static void guest_setpan(uint32_t buf, int32_t v)
{
    uint32_t a[] = {(uint32_t)v};
    CHECK_EQ(com(buf, 16, a, 1), 0);
}
static void guest_setfreq(uint32_t buf, uint32_t hz)
{
    uint32_t a[] = {hz};
    CHECK_EQ(com(buf, 17, a, 1), 0);
}

/* ---- the sink: SDL audio thread -> accumulator (single consumer) ----- */
#define ACC_FRAMES 24576u
#define PULL_DEADLINE_MS 5000u
#define STILL_MS 150u

static float acc[ACC_FRAMES * D2R_MIXER_CHANNELS];

typedef struct {
    d2r_dsound_output_render_fn render;         /* the adapter's callback   */
    void *render_user;
    uint32_t cap;
    atomic_uint entries, exits, active;         /* pull census              */
    atomic_uint frames;                         /* frames published to acc  */
    atomic_int first_audio;                     /* block index or -1        */
    atomic_int capped;
} sink;

static sink g_sink;
static atomic_int g_arena_bad;

static void sink_init(sink *s)
{
    memset(s, 0, sizeof *s);
    s->cap = ACC_FRAMES;
    atomic_init(&s->entries, 0);
    atomic_init(&s->exits, 0);
    atomic_init(&s->active, 0);
    atomic_init(&s->frames, 0);
    atomic_init(&s->first_audio, -1);
    atomic_init(&s->capped, 0);
}

/* Runs ONLY on SDL's audio thread. Wraps the real adapter render (the
 * chain the wave-31 hooks wrap) and appends the drained block contiguously.
 * Main reads content only after the close join fence. */
static void sink_render(void *user, float *out, uint32_t frames)
{
    sink *s = user;
    uint32_t have, take, i;

    if (d2r_load32(mem, SENT, 0) != SENTINEL)
        atomic_store(&g_arena_bad, 1);
    atomic_fetch_add(&s->entries, 1);
    atomic_fetch_add(&s->active, 1);

    have = atomic_load_explicit(&s->frames, memory_order_relaxed);
    s->render(s->render_user, out, frames);     /* adapter -> mixer         */

    if (atomic_load(&s->first_audio) < 0) {
        for (i = 0; i < frames * D2R_MIXER_CHANNELS; i++)
            if (out[i] != 0.0f) {
                atomic_store(&s->first_audio, (int)have);
                break;
            }
    }
    take = frames;
    if (have >= s->cap) {
        atomic_store(&s->capped, 1);
        take = 0;
    } else if (take > s->cap - have) {
        take = s->cap - have;
        atomic_store(&s->capped, 1);
    }
    if (take > 0) {
        memcpy(acc + (size_t)have * D2R_MIXER_CHANNELS, out,
               (size_t)take * D2R_MIXER_CHANNELS * sizeof(float));
        atomic_store_explicit(&s->frames, have + take, memory_order_release);
    }

    atomic_fetch_sub(&s->active, 1);
    atomic_fetch_add(&s->exits, 1);
}

/* Wave-31 hook shape: forward to the shipped SDL hooks with our render
 * wrapped in (exactly open_output/start_output/close_output there). */
static void *hook_open(void *user, d2r_dsound_output_render_fn render,
                       void *render_user)
{
    sink *s = user;
    s->render = render;
    s->render_user = render_user;
    return d2r_apple_audio_sdl_hooks()->open(NULL, sink_render, s);
}
static int hook_start(void *user, void *stream)
{
    (void)user;
    return d2r_apple_audio_sdl_hooks()->start(NULL, stream);
}
static void hook_close(void *user, void *stream)
{
    (void)user;
    d2r_apple_audio_sdl_hooks()->close(NULL, stream);
}
static const d2r_dsound_output_hooks g_hooks = {hook_open, hook_start,
                                                hook_close};

static uint32_t drained(void)
{
    return atomic_load(&g_sink.frames);
}

static int wait_frames(uint32_t target)
{
    const Uint64 deadline = SDL_GetTicks() + PULL_DEADLINE_MS;
    while (drained() < target) {
        if (SDL_GetTicks() >= deadline)
            return 0;
        SDL_Delay(1);
    }
    return 1;
}

/* Open the output (starts pulling immediately — wave-31's ownership model)
 * and close it with the join fence + quiescence checks. */
static void output_close(void)
{
    d2r_dsound_output_close();                  /* SDL_DestroyAudioStream   */
    SDL_Delay(STILL_MS);                        /* no pulls post-join       */
    CHECK_EQ(atomic_load(&g_sink.entries), atomic_load(&g_sink.exits));
    CHECK_EQ(atomic_load(&g_sink.active), 0);
    CHECK_EQ(atomic_load(&g_sink.capped), 0);
    CHECK(!atomic_load(&g_arena_bad));
}

/* ---- scenario 1: drain-before-play negative ---------------------------- */
static void scenario_silence(void)
{
    uint32_t buf = guest_create_buffer(1, RATE, A_FRAMES, a_iv);
    uint32_t base, end, play, write, e0, i;
    int nonzero = 0;

    if (buf == 0) return;
    CHECK_EQ(guest_status(buf), 0);             /* loaded but not playing   */

    e0 = atomic_load(&g_sink.entries);
    base = drained();
    CHECK(d2r_dsound_output_open(&g_hooks, &g_sink) == 0);
    CHECK(wait_frames(base + 1024));
    output_close();

    CHECK(atomic_load(&g_sink.entries) > e0);   /* the device really pulled */
    end = drained();
    CHECK(end >= base + 1024);
    for (i = (size_t)base * 2; i < (size_t)end * 2; i++)
        if (acc[i] != 0.0f) nonzero = 1;
    CHECK(!nonzero);                            /* silence, byte for byte   */
    CHECK_EQ(guest_status(buf), 0);
    guest_position(buf, &play, &write);
    CHECK_EQ(play, 0);                          /* cursor never moved       */
    CHECK_EQ(write, 0);                         /* write == play when idle  */
}

/* ---- scenario 2: composed drain + analytic oracle pins ------------------ */
static void scenario_compose(void)
{
    uint32_t buf = guest_create_buffer(1, RATE, A_FRAMES, a_iv);
    uint32_t base, end, play, write, i;
    int nonzero = 0;

    if (buf == 0) return;
    /* gain-neutral controls through the COM chain (hash-neutral too:
     * volume/pan 0 cdb and frequency 0 = source rate are exact identities) */
    guest_setvolume(buf, 0);
    guest_setpan(buf, 0);
    guest_setfreq(buf, 0);

    guest_play(buf, 0);
    CHECK_EQ(guest_status(buf), 1);             /* DSBSTATUS_PLAYING        */

    base = drained();
    CHECK(d2r_dsound_output_open(&g_hooks, &g_sink) == 0);
    CHECK(wait_frames(base + 1024));
    CHECK_EQ(guest_status(buf), 1);
    guest_position(buf, &play, &write);
    CHECK(play >= 2048 && play < A_FRAMES * 2); /* advancing, in range      */
    CHECK(wait_frames(base + 2048));
    {
        uint32_t play2, write2;
        guest_position(buf, &play2, &write2);
        CHECK(play2 > play);                    /* moves with drained frames */
    }
    CHECK(wait_frames(base + A_FRAMES + 512));  /* past natural end         */
    CHECK_EQ(guest_status(buf), 0);             /* one-shot finished        */
    guest_position(buf, &play, &write);
    CHECK_EQ(play, 0);                          /* async-lifecycle: reset   */
    CHECK_EQ(write, 0);
    output_close();

    end = drained();
    CHECK(end >= base + A_FRAMES + 512);
    /* analytic oracle: bit-exact bytes + FNV over the whole buffer body */
    CHECK(memcmp(acc + (size_t)base * 2, exp_a, sizeof exp_a) == 0);
    check_hash("compose_guest_mono",
               fnv1a(acc + (size_t)base * 2, sizeof exp_a),
               fnv1a(exp_a, sizeof exp_a));
    /* determinism cornerstone: the FIRST pull of this scenario already
     * carried authored audio — the prefix is pacing-independent */
    CHECK_EQ(atomic_load(&g_sink.first_audio), base);
    /* silence window past the natural end */
    for (i = (size_t)(base + A_FRAMES) * 2;
         i < (size_t)(base + A_FRAMES + 512) * 2; i++)
        if (acc[i] != 0.0f) nonzero = 1;
    CHECK(!nonzero);
    check_hash("compose_guest_silence",
               fnv1a(acc + (size_t)(base + A_FRAMES) * 2,
                     512u * 2u * sizeof(float)),
               fnv1a(zeros, 512u * 2u * sizeof(float)));

    guest_stop(buf);                            /* after finish: still OK   */
    guest_stop(buf);                            /* double stop idempotent   */
    CHECK_EQ(guest_status(buf), 0);
}

/* ---- scenario 3: explicit stop mid-drain, stereo ------------------------ */
static void scenario_stop(void)
{
    uint32_t buf = guest_create_buffer(2, RATE, B_FRAMES, b_iv);
    uint32_t base, end, play, write, play3, write3, play4, write4, f;
    size_t audio_end, i;

    if (buf == 0) return;
    guest_play(buf, 0);
    CHECK_EQ(guest_status(buf), 1);

    base = drained();
    CHECK(d2r_dsound_output_open(&g_hooks, &g_sink) == 0);
    CHECK(wait_frames(base + 1024));
    CHECK_EQ(guest_status(buf), 1);
    guest_position(buf, &play, &write);
    CHECK(play >= 4096 && play < B_FRAMES * 4); /* stereo align 4          */
    CHECK(wait_frames(base + 2048));
    {
        uint32_t play2, write2;
        guest_position(buf, &play2, &write2);
        CHECK(play2 > play);
        CHECK_EQ(guest_status(buf), 1);
    }

    guest_stop(buf);                            /* explicit stop mid-drain  */
    CHECK_EQ(guest_status(buf), 0);
    guest_position(buf, &play3, &write3);
    CHECK(wait_frames(base + 12288));           /* device still pulling     */
    guest_position(buf, &play4, &write4);
    CHECK_EQ(play4, play3);                     /* cursor frozen by stop    */
    CHECK_EQ(write4, play3);                    /* write == play when idle  */
    guest_stop(buf);                            /* double stop idempotent   */
    CHECK_EQ(guest_status(buf), 0);
    output_close();

    end = drained();
    CHECK(end >= base + 12288);
    /* audio prefix matches the oracle bit-exact; tail is exact silence */
    audio_end = base;
    for (f = base; f < end; f++)
        if (acc[(size_t)f * 2] != 0.0f || acc[(size_t)f * 2 + 1] != 0.0f)
            audio_end = f + 1;
    CHECK(audio_end > base);                    /* audio really drained     */
    CHECK(audio_end <= base + B_FRAMES);        /* never past buffer end    */
    CHECK(memcmp(acc + (size_t)base * 2, exp_b,
                 (audio_end - base) * 2 * sizeof(float)) == 0);
    for (i = audio_end * 2; i < (size_t)end * 2; i++)
        if (acc[i] != 0.0f) { CHECK(0 && "post-stop tail not silent"); break; }
    CHECK(end >= TAIL && end - TAIL >= audio_end);
    check_hash("stop_guest_tail",
               fnv1a(acc + (size_t)(end - TAIL) * 2, sizeof zeros),
               fnv1a(zeros, sizeof zeros));
    if (g_print)
        printf("info: stop scenario drained to %u, audio prefix %u frames\n",
               end, (uint32_t)audio_end - base);
}

/* ---- main ---------------------------------------------------------------- */
int main(int argc, char **argv)
{
    uint32_t count;
    const d2r_target *targets;

    g_print = argc > 1 && strcmp(argv[1], "--print-hashes") == 0;
    alarm(60);   /* bounded: every wait inside is deadline-limited too */

    CHECK(setenv("SDL_AUDIO_DRIVER", "dummy", 1) == 0);
    CHECK(SDL_Init(0));
    CHECK(d2r_sdl_audio_init() == 0);
    {
        const char *drv = SDL_GetCurrentAudioDriver();
        CHECK(drv != NULL && strcmp(drv, "dummy") == 0);
    }

    author_samples();

    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (mem == NULL)
        return 1;
    CHECK(d2r_mem_map(mem, DATA, 4096, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    wr(SENT, SENTINEL);
    targets = d2r_dsound_targets(&count);
    d2r_dispatch_init(mem, targets, count);
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);
    CHECK(d2r_dsound_init(mem, D2R_DSOUND_MIX) == 0);
    sink_init(&g_sink);
    atomic_init(&g_arena_bad, 0);

    scenario_silence();
    scenario_compose();
    scenario_stop();

    /* teardown: close (done, fenced) -> adapter shutdown (releases all COM
     * objects, unmaps the region) -> TEB unbind -> dispatch -> arena last
     * (the wave-31 frozen closure order). */
    d2r_dsound_output_close();                  /* idempotent no-op now     */
    d2r_dsound_shutdown();
    CHECK(d2r_mem_is_free(mem, D2R_DSOUND_REGION, 4096));
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    memset(&cpu, 0, sizeof cpu);
    CHECK(d2r_mem_destroy(mem) == 0);
    mem = NULL;

    if (g_print)
        printf("info: drained=%u pulls=%u first_audio=%d\n", drained(),
               atomic_load(&g_sink.entries),
               atomic_load(&g_sink.first_audio));

    d2r_sdl_audio_quit();
    SDL_Quit();

    alarm(0);
    if (g_failures != 0) {
        printf("audio session compose: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("audio session compose: PASS guest COM buffer -> DSOUND adapters "
           "-> mixer -> SDL3 dummy callback, analytic FNV oracle, "
           "lifecycle + negative controls (%d checks)\n", g_checks);
    return 0;
}
