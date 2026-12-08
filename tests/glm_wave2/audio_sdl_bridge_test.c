/* tests/glm_wave2/audio_sdl_bridge_test.c — SDL3 callback pull bridge for
 * the verified production render path (wave 44 glm2-audio-sdl-bridge).
 *
 * Composes two shipped, previously separate lanes in one process:
 *
 *   - the production evidence path (tests/glm_wave2/audio_production_test.c,
 *     docs/fleet/AUDIO_PRODUCTION_EVIDENCE.md): authored PCM16 WAV bytes ->
 *     d2r_wav_parse -> d2r_mixer voices (a looping whole-buffer sample
 *     voice + a one-shot streaming voice pulled through the production
 *     stream-read callback), pinned FNV-1a content oracles;
 *   - the wave-31 SDL dummy output lane (platform/host/sdl_audio.c,
 *     docs/fleet/AUDIO_ASYNC_LIFECYCLE.md): SDL3 device stream on the
 *     dummy audio driver, whose audio thread invokes the published stream
 *     callback with a real `additional_amount` request, which renders
 *     512-frame blocks through the mixer and pushes them into the stream.
 *
 * The difference from the production test: the frames are pulled by the
 * REAL SDL callback on SDL's audio thread — the main thread never renders.
 * Where the production test calls d2r_mixer_render 32 times from main, the
 * pull here is driven by SDL dummy-driver pacing (observed on this host:
 * 1024-frame device requests, rendered as 512-frame blocks, real-time at
 * 48 kHz). d2r_mixer_render is a pure per-frame function of voice state,
 * so the concatenated byte stream of the first 7680 output frames is
 * bit-identical to the production evidence's 32 x 240-frame render
 * sequence regardless of callback chunking; the pins below prove exactly
 * that:
 *
 *   bridge_cycle1   = production compose_cycle1 = 0x8e5f18b0
 *   bridge_full     = production compose_full   = 0x0a9c7aa4
 *   bridge_restart  = production lifecycle_first/restart = 0x6ec7c885
 *                     (fresh mixer, looping mono voice only, first 240
 *                     frames pulled through the same SDL lane)
 *
 * Determinism design (single consumer): SDL's audio thread is the ONLY
 * renderer. Each pull renders into the sink block and appends it
 * contiguously to a monotonic accumulation buffer, publishing the frame
 * count with a release store. Main never touches the mixer or the buffer
 * while the stream lives; it reads content only after d2r_sdl_audio_close,
 * whose SDL_DestroyAudioStream joins the audio thread — the same lifetime
 * fence the wave-31 lane documents. All bounded waits are deadline- and
 * alarm-protected; nothing blocks indefinitely.
 *
 * Lifecycle per scenario: open (starts paused) -> start -> bounded
 * callback pulls -> pause (frozen pulls) -> resume (pulls restart) ->
 * close (join fence) -> post-close quiescence: entries == exits, no
 * active render, pull count stable, no cap/put failures.
 *
 * Link set (shipped sources only, nothing invented):
 *
 *   tests/glm_wave2/audio_sdl_bridge_test.c runtime/src/mixer.c
 *   runtime/src/wavfile.c platform/host/sdl_audio.c
 *
 * Reproduce (repository root, unique output dir per run; needs SDL3 dev
 * files, present on this host as sdl3 3.4.16):
 *
 *   out=$(mktemp -d build/glm2-audio-sdl-bridge/run-XXXXXXXX); mkdir -p "$out"
 *   srcs="tests/glm_wave2/audio_sdl_bridge_test.c runtime/src/mixer.c \
 *         runtime/src/wavfile.c platform/host/sdl_audio.c"
 *   for cc in gcc clang; do
 *     $cc -std=c11 -O0 -g -Wall -Wextra -Werror -ffp-contract=off \
 *         -Iruntime/include -Iplatform/host $(pkg-config --cflags sdl3) \
 *         -o "$out/$cc" $srcs $(pkg-config --libs sdl3) -pthread -lm
 *     timeout 60s "$out/$cc"
 *   done
 *
 * Honesty: the SDL3 dummy driver pulls to a null sink — real callback
 * pulls with real pacing, but no speaker/device playback is claimed.
 * Guest-facing DSOUND activation remains the documented failure stub;
 * device audio stays the Apple shell's job (see the production evidence
 * and activation contract docs). This lane adds no DLL export evidence.
 *
 * `--print-hashes` prints the computed FNV-1a constants instead of
 * asserting them (regeneration aid; every other check still runs).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <stdatomic.h>

#include "d2r/mixer.h"
#include "d2r/wavfile.h"
#include "sdl_audio.h"

/* ---- check harness ------------------------------------------------------- */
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

/* 32-bit FNV-1a, same shape as the shipped dc6/dcc/dt1 test oracles. */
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

/* Hash oracle: assert against the pinned constant, or print the computed
 * value when regenerating constants with --print-hashes. */
static void check_hash(const char *what, uint32_t got, uint32_t want)
{
    if (g_print)
        printf("hash %-16s %08x\n", what, got);
    CHECK_EQ(got, want);
}

/* ---- authored WAV construction (synthetic bytes only; verbatim from
 * tests/glm_wave2/audio_production_test.c so the mixer consumes exactly
 * the production evidence's samples) --------------------------------------- */
static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v)
{
    put16(p, (uint16_t)(v & 0xFFFFu));
    put16(p + 2, (uint16_t)(v >> 16));
}

/* Deterministic linear-congruential pattern: irregular values, no game
 * data, identical on every run and platform. */
static uint32_t lcg_state = 0x12345678u;
static uint32_t lcg(void)
{
    lcg_state = lcg_state * 1103515245u + 12345u;
    return lcg_state >> 8;
}

#define MONO_FRAMES   256u
#define MONO_RATE     22050u
#define STEREO_FRAMES 720u                    /* exactly 3 production cycles */
#define STEREO_RATE   48000u

static uint32_t g_mono[MONO_FRAMES];
static uint32_t g_stereo_l[STEREO_FRAMES], g_stereo_r[STEREO_FRAMES];

static void author_samples(void)
{
    uint32_t i;
    for (i = 0; i < MONO_FRAMES; i++)
        g_mono[i] = lcg() % 6000u;
    for (i = 0; i < STEREO_FRAMES; i++) {
        g_stereo_l[i] = lcg() % 4000u;
        g_stereo_r[i] = (g_stereo_l[i] * 3u + i * 7u) % 5000u;
    }
}

static int16_t mono_sample(uint32_t i)
{
    return (int16_t)(g_mono[i] - 3000u);      /* -3000 .. 2999 */
}
static int16_t stereo_l(uint32_t i)
{
    return (int16_t)(g_stereo_l[i] - 2000u);  /* -2000 .. 1999 */
}
static int16_t stereo_r(uint32_t i)
{
    return (int16_t)(g_stereo_r[i] - 2500u);  /* -2500 .. 2499 */
}

/* Build a real 16-bit PCM RIFF file: fmt + an unknown odd-sized LIST chunk
 * (exercises skip + pad byte) + data. Returns the total byte count. */
static size_t build_wav_pcm16(uint8_t *buf, size_t cap, uint16_t channels,
                              uint32_t rate, const int16_t *interleaved,
                              uint32_t frames)
{
    const uint32_t data_bytes = frames * (uint32_t)channels * 2u;
    const uint32_t list_bytes = 5u;           /* odd: forces a pad byte */
    const uint32_t riff_bytes = 4u /* "WAVE" */ + 8u + 16u + 8u + list_bytes +
                                1u + 8u + data_bytes;
    size_t o = 0;
    uint32_t i;

    if (cap < 12u + (size_t)riff_bytes)
        return 0;

    memcpy(buf + o, "RIFF", 4); o += 4;
    put32(buf + o, riff_bytes); o += 4;
    memcpy(buf + o, "WAVE", 4); o += 4;
    memcpy(buf + o, "fmt ", 4); o += 4;
    put32(buf + o, 16); o += 4;
    put16(buf + o, D2R_WAV_TAG_PCM); o += 2;
    put16(buf + o, channels); o += 2;
    put32(buf + o, rate); o += 4;
    put32(buf + o, rate * (uint32_t)channels * 2u); o += 4;   /* byte rate */
    put16(buf + o, (uint16_t)(channels * 2u)); o += 2;        /* align */
    put16(buf + o, 16); o += 2;                               /* bits */
    memcpy(buf + o, "LIST", 4); o += 4;
    put32(buf + o, list_bytes); o += 4;
    memcpy(buf + o, "INFO", 4); o += 4;
    buf[o++] = 0x2A;
    buf[o++] = 0x00;                          /* pad byte */
    memcpy(buf + o, "data", 4); o += 4;
    put32(buf + o, data_bytes); o += 4;
    for (i = 0; i < frames * (uint32_t)channels; i++) {
        put16(buf + o, (uint16_t)interleaved[i]);
        o += 2;
    }
    return o;
}

static void build_mono_interleaved(int16_t *dst, uint32_t frames)
{
    uint32_t i;
    for (i = 0; i < frames; i++)
        dst[i] = mono_sample(i);
}

static void build_stereo_interleaved(int16_t *dst, uint32_t frames)
{
    uint32_t i;
    for (i = 0; i < frames; i++) {
        dst[2 * i] = stereo_l(i);
        dst[2 * i + 1] = stereo_r(i);
    }
}

/* ---- mixer voice helpers (production shapes) ------------------------------ */
typedef struct {
    const int16_t *samples;                 /* decoded interleaved frames */
    uint32_t frames, channels, pos;
} wav_stream;

/* Production-shaped pull: sequential frames, 0 = end of stream. */
static uint32_t stream_read(void *user, int16_t *dst, uint32_t frames)
{
    wav_stream *s = user;
    uint32_t n = s->frames - s->pos;
    if (n > frames)
        n = frames;
    memcpy(dst, s->samples + (size_t)s->pos * s->channels,
           (size_t)n * s->channels * sizeof(int16_t));
    s->pos += n;
    return n;
}

static void play_sample_voice(d2r_mixer *m, const d2r_wav *w,
                              d2r_mixer_voice *out)
{
    d2r_mixer_voice_opts o;
    memset(&o, 0, sizeof o);
    o.sample.samples = w->samples;
    o.sample.frame_count = w->frame_count;
    o.sample.channels = w->channels;
    o.sample.sample_rate = w->sample_rate;
    o.loop_count = D2R_MIXER_LOOP_FOREVER;
    CHECK(d2r_mixer_play(m, &o, out) == D2R_MIXER_OK);
    CHECK(*out != 0);
}

/* ---- the bridge: SDL audio thread -> accumulation buffer ------------------ */
enum { CYCLES = 32, FRAMES_PER_CYCLE = 240 };
#define PIN_FRAMES (CYCLES * FRAMES_PER_CYCLE)      /* 7680 pinned frames */

/* Hard ceiling per scenario: the accumulator stops accepting pulls beyond
 * `cap`. The dummy driver paces at real time (observed: 512-frame render
 * blocks ~ every 10.7 ms), so the observed overshoot past a wakeup is a
 * couple of blocks; 8192 frames of slack is an order of magnitude above
 * anything this driver can deliver between a deadline poll and a pause. */
#define PULL_CAP(pin) ((pin) + 8192u)

/* Wait deadline for bounded pulls; alarm(60) bounds the whole process. */
#define PULL_DEADLINE_MS 5000u
#define SETTLE_MS  250u                     /* > one device buffer period */
#define STILL_MS   150u                     /* expected ~14 pull blocks   */

static float acc[PULL_CAP(PIN_FRAMES) * D2R_MIXER_CHANNELS];

typedef struct {
    d2r_mixer *mixer;
    uint32_t cap;
    atomic_uint entries, exits, active;     /* render-sink call census    */
    atomic_uint frames;                     /* frames published to acc    */
    atomic_int census_first;                /* active voices at 1st pull  */
    atomic_int capped;                      /* accumulator ceiling hit    */
} bridge;

/* The render sink in the shipped pull chain: platform/host/sdl_audio.c's
 * stream callback receives SDL's `additional_amount` request on the audio
 * thread and calls this for each fixed 512-frame block (sdl_audio.h
 * contract: fill every frame). We mix through the real deterministic
 * render path and append the block contiguously to the accumulator.
 * Single consumer: only SDL's audio thread runs this; main reads the
 * published count while running and the bytes only after the close fence. */
static void bridge_render(void *user, float *out, uint32_t frames)
{
    bridge *b = user;
    uint32_t have, take;

    if (atomic_fetch_add(&b->entries, 1) == 0)   /* first pull: census */
        atomic_store(&b->census_first,
                     (int)d2r_mixer_active_voices(b->mixer));
    atomic_fetch_add(&b->active, 1);

    d2r_mixer_render(b->mixer, out, frames);     /* the production path */

    have = atomic_load_explicit(&b->frames, memory_order_relaxed);
    take = frames;
    if (have >= b->cap) {
        atomic_store(&b->capped, 1);
        take = 0;
    } else if (take > b->cap - have) {
        take = b->cap - have;
        atomic_store(&b->capped, 1);
    }
    if (take > 0) {
        memcpy(acc + (size_t)have * D2R_MIXER_CHANNELS, out,
               (size_t)take * D2R_MIXER_CHANNELS * sizeof(float));
        atomic_store_explicit(&b->frames, have + take,
                              memory_order_release);
    }

    atomic_fetch_sub(&b->active, 1);
    atomic_fetch_add(&b->exits, 1);
}

static void bridge_init(bridge *b, d2r_mixer *mixer, uint32_t cap)
{
    memset(b, 0, sizeof *b);
    b->mixer = mixer;
    b->cap = cap;
    atomic_init(&b->entries, 0);
    atomic_init(&b->exits, 0);
    atomic_init(&b->active, 0);
    atomic_init(&b->frames, 0);
    atomic_init(&b->census_first, -1);
    atomic_init(&b->capped, 0);
}

/* Bounded wait until `target` frames have been pulled. Returns 0 (counted
 * as a check failure by the caller) when the deadline passes first; every
 * later check still runs, nothing blocks. */
static int wait_frames(const bridge *b, uint32_t target)
{
    const Uint64 deadline = SDL_GetTicks() + PULL_DEADLINE_MS;
    while (atomic_load(&b->frames) < target) {
        if (SDL_GetTicks() >= deadline)
            return 0;
        SDL_Delay(1);
    }
    return 1;
}

/* ---- scenario 1: the production composition pulled by SDL ---------------- */
static void scenario_production(const d2r_wav *mono, const d2r_wav *stereo)
{
    bridge b;
    d2r_mixer *m = d2r_mixer_create(16);
    wav_stream ws;
    d2r_mixer_voice v_music = 0, v_stream = 0;
    d2r_mixer_voice_opts o;
    SDL_AudioStream *stream;
    uint32_t c1, c2, final;

    CHECK(m != NULL);
    if (m == NULL)
        return;
    CHECK_EQ(d2r_mixer_max_voices(m), 16);
    CHECK(d2r_mixer_set_master(m, 0) == D2R_MIXER_OK);

    /* voice 1: whole-buffer looping sample voice from the authored mono wav */
    play_sample_voice(m, mono, &v_music);

    /* voice 2: one-shot streaming voice pulled from the decoded stereo wav
     * through the production stream-read callback */
    ws.samples = stereo->samples;
    ws.frames = stereo->frame_count;
    ws.channels = stereo->channels;
    ws.pos = 0;
    memset(&o, 0, sizeof o);
    o.stream.read = stream_read;
    o.stream.user = &ws;
    o.stream.channels = stereo->channels;
    o.stream.sample_rate = stereo->sample_rate;
    CHECK(d2r_mixer_play(m, &o, &v_stream) == D2R_MIXER_OK);
    CHECK(v_stream != 0);
    CHECK_EQ(d2r_mixer_active_voices(m), 2);

    bridge_init(&b, m, PULL_CAP(PIN_FRAMES));

    /* the wave-31 lane's open path: SDL3 device stream on the dummy
     * driver, created paused, wired to the shipped stream callback */
    stream = d2r_sdl_audio_open_renderer(bridge_render, &b);
    CHECK(stream != NULL);
    CHECK(SDL_AudioStreamDevicePaused(stream));        /* starts paused */

    CHECK(d2r_sdl_audio_start(stream) == 0);           /* device -> pulls */
    CHECK(!SDL_AudioStreamDevicePaused(stream));
    CHECK(wait_frames(&b, PIN_FRAMES));                /* bounded pulls   */

    /* pause: the device stops generating; after a settle window (any
     * in-flight pull is long done at this pacing) the pull count must be
     * frozen across a bounded stillness window. Bounded observation, not
     * a proof about arbitrary future time. */
    CHECK(SDL_PauseAudioStreamDevice(stream));
    CHECK(SDL_AudioStreamDevicePaused(stream));
    SDL_Delay(SETTLE_MS);
    c1 = atomic_load(&b.frames);
    SDL_Delay(STILL_MS);
    c2 = atomic_load(&b.frames);
    CHECK_EQ(c2, c1);

    /* resume: pulls restart and advance past the paused position */
    CHECK(d2r_sdl_audio_start(stream) == 0);
    CHECK(!SDL_AudioStreamDevicePaused(stream));
    CHECK(wait_frames(&b, c2 + FRAMES_PER_CYCLE));

    /* close while the mixer and both voices are live: SDL_DestroyAudioStream
     * joins the audio thread — the wave-31 lifetime fence. */
    CHECK(SDL_PauseAudioStreamDevice(stream));
    SDL_Delay(SETTLE_MS);
    d2r_sdl_audio_close(stream);
    stream = NULL;

    /* ---- everything below reads shared state after the join fence ---- */
    final = atomic_load(&b.frames);
    SDL_Delay(STILL_MS);
    CHECK_EQ(atomic_load(&b.frames), final);           /* quiescent   */
    CHECK_EQ(atomic_load(&b.entries), atomic_load(&b.exits));
    CHECK_EQ(atomic_load(&b.active), 0);
    CHECK(atomic_load(&b.entries) >= 2);
    CHECK_EQ(atomic_load(&b.capped), 0);
    CHECK_EQ(atomic_load(&b.census_first), 2);  /* both voices at pull 1 */
    CHECK_EQ(d2r_mixer_active_voices(m), 1);    /* stream voice retired  */
    CHECK_EQ(ws.pos, stereo->frame_count);      /* drained exactly once  */

    /* content pins: bit-identical to the production evidence values even
     * though every byte was pulled by the SDL callback */
    check_hash("bridge_cycle1",
               fnv1a(acc,
                     FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS * sizeof(float)),
               0x8e5f18b0u);
    check_hash("bridge_full",
               fnv1a(acc, PIN_FRAMES * D2R_MIXER_CHANNELS * sizeof(float)),
               0x0a9c7aa4u);
    if (g_print)
        printf("bridge info: %u pull blocks, %u frames (%u pinned)\n",
               atomic_load(&b.entries), final, PIN_FRAMES);

    d2r_mixer_destroy(m);
}

/* ---- scenario 2: mono-only restart pin through the same SDL lane ---------- */
static void scenario_restart(const d2r_wav *mono)
{
    bridge b;
    d2r_mixer *m = d2r_mixer_create(4);
    d2r_mixer_voice v = 0;
    SDL_AudioStream *stream;

    CHECK(m != NULL);
    if (m == NULL)
        return;

    play_sample_voice(m, mono, &v);
    CHECK_EQ(d2r_mixer_active_voices(m), 1);

    bridge_init(&b, m, PULL_CAP(FRAMES_PER_CYCLE));
    stream = d2r_sdl_audio_open_renderer(bridge_render, &b);
    CHECK(stream != NULL);
    CHECK(SDL_AudioStreamDevicePaused(stream));
    CHECK(d2r_sdl_audio_start(stream) == 0);
    CHECK(wait_frames(&b, FRAMES_PER_CYCLE));

    CHECK(SDL_PauseAudioStreamDevice(stream));
    SDL_Delay(SETTLE_MS);
    d2r_sdl_audio_close(stream);                 /* join fence */
    stream = NULL;

    CHECK_EQ(atomic_load(&b.entries), atomic_load(&b.exits));
    CHECK_EQ(atomic_load(&b.active), 0);
    CHECK_EQ(atomic_load(&b.capped), 0);
    CHECK_EQ(atomic_load(&b.census_first), 1);   /* looping voice only */
    CHECK_EQ(d2r_mixer_active_voices(m), 1);     /* loop persists      */

    /* the production evidence's restart oracle, reproduced through the
     * SDL pull instead of a main-thread render call */
    check_hash("bridge_restart",
               fnv1a(acc,
                     FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS * sizeof(float)),
               0x6ec7c885u);

    d2r_mixer_destroy(m);
}

/* ---- main ----------------------------------------------------------------- */
int main(int argc, char **argv)
{
    uint8_t wav_buf[4096];
    int16_t mono_iv[MONO_FRAMES], stereo_iv[STEREO_FRAMES * 2];
    d2r_wav *mono = NULL, *stereo = NULL;
    size_t n;

    g_print = argc > 1 && strcmp(argv[1], "--print-hashes") == 0;
    alarm(60);   /* bounded: every wait inside is deadline-limited too, but
                  * a stuck lane must fail loudly, not hang an aggregate */

    CHECK(setenv("SDL_AUDIO_DRIVER", "dummy", 1) == 0);
    CHECK(SDL_Init(0));
    CHECK(d2r_sdl_audio_init() == 0);
    {
        const char *drv = SDL_GetCurrentAudioDriver();
        CHECK(drv != NULL && strcmp(drv, "dummy") == 0);
    }

    /* Author the exact production evidence WAV assets and decode them
     * through the production parser. */
    author_samples();
    build_mono_interleaved(mono_iv, MONO_FRAMES);
    n = build_wav_pcm16(wav_buf, sizeof wav_buf, 1, MONO_RATE, mono_iv,
                        MONO_FRAMES);
    CHECK(n > 44);
    CHECK(d2r_wav_parse(wav_buf, n, &mono) == D2R_WAV_OK);
    CHECK(mono != NULL && mono->frame_count == MONO_FRAMES &&
          mono->channels == 1 && mono->sample_rate == MONO_RATE &&
          mono->src_tag == D2R_WAV_TAG_PCM && mono->src_bits == 16);
    CHECK(mono != NULL &&
          memcmp(mono->samples, mono_iv, sizeof mono_iv) == 0);

    build_stereo_interleaved(stereo_iv, STEREO_FRAMES);
    n = build_wav_pcm16(wav_buf, sizeof wav_buf, 2, STEREO_RATE, stereo_iv,
                        STEREO_FRAMES);
    CHECK(n > 44);
    CHECK(d2r_wav_parse(wav_buf, n, &stereo) == D2R_WAV_OK);
    CHECK(stereo != NULL && stereo->frame_count == STEREO_FRAMES &&
          stereo->channels == 2 && stereo->sample_rate == STEREO_RATE &&
          stereo->src_tag == D2R_WAV_TAG_PCM && stereo->src_bits == 16);
    CHECK(stereo != NULL &&
          memcmp(stereo->samples, stereo_iv, sizeof stereo_iv) == 0);

    if (mono == NULL || stereo == NULL)
        return 1;

    scenario_production(mono, stereo);
    scenario_restart(mono);

    /* clean teardown: assets first, then the SDL subsystems */
    d2r_wav_free(stereo);
    d2r_wav_free(mono);
    d2r_sdl_audio_quit();
    SDL_Quit();

    alarm(0);
    if (g_failures != 0) {
        printf("audio sdl bridge: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("audio sdl bridge: PASS dummy-driver SDL3 callback pulls the "
           "production render path with exact FNV-1a oracles, pause/resume "
           "lifecycle, clean join (%d checks)\n", g_checks);
    return 0;
}
