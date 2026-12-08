/* tests/glm_wave2/mixer_perf_bench.c — wave 44 glm2-mixer-perf-bench lane.
 *
 * Deterministic performance baseline harness for the shipped render/audio
 * hot paths, using the published MPix/s methodology of the palette bench
 * (runtime/src/palette_test.c) so numbers stay comparable: fixed authored
 * inputs, warmup pass, median of K=7 timed runs, throughput + per-unit
 * time, stable "key: value" output lines.
 *
 * What is measured (suite=result lines):
 *   render       — d2r_mixer_render, N voices x M output frames, sample
 *                  voices looping forever; layout=friendly is stereo
 *                  48000 Hz rate-matched sources (no interpolation error,
 *                  dense interleaved access), layout=hostile is mono
 *                  22050 Hz sources at their native rate (every output
 *                  frame resamples, mono->stereo duplication).
 *   render_s16   — the clamped/rounded device-format path.
 *   render_stream— voices pulled through d2r_mixer_stream read callbacks
 *                  (ring-buffer fill included; callback cost is part of
 *                  the measurement and is authored here).
 *   parse        — d2r_wav_parse on authored PCM16 and IMA ADPCM fixtures
 *                  (decode + malloc included; input MB/s reported).
 *
 * NOT benchmarked here (fleet decisions, see docs/fleet/PERF_BASELINES.md):
 *   - palette.c: the published convention and numbers already live in
 *     runtime/src/palette_test.c and docs/reversing/VIDEO_ABI.md §5; this
 *     lane cites them instead of re-measuring.
 *   - raster.c: no lane owns a raster.c benchmark in wave 44; skipped.
 *
 * Content self-verification: the composed render (16 voices, 64 passes x
 * 480 frames, float and s16) and both decoded WAV fixtures hash once
 * against pinned FNV-1a constants, so a future optimization that changes
 * output is caught by the same binary that measures it. Compile with
 * -ffp-contract=off (as tests/glm_wave2/audio_production_test.c does) so
 * the pins are bit-identical across gcc/clang and -O0/-O2 on this IEEE
 * float/double host.
 *
 * Exact link set — copied from the shipped audio lanes (AUDIO_STUB_TEST_SRC
 * plus the generic runtime rule's mixer.c/wavfile.c; the two TEB fakes
 * below stand in for winshim.c exactly as the shipped audio tests do):
 *
 *   tests/glm_wave2/mixer_perf_bench.c
 *   runtime/src/mixer.c runtime/src/wavfile.c
 *   runtime/src/audio_stub_adapters.c runtime/src/dispatch.c
 *   runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c
 *   -pthread -lm
 *
 * Reproduce (repository root; unique per-run dir, single thread, be nice
 * to concurrent fleet lanes):
 *
 *   out=$(mktemp -d build/glm2-mixer-perf/run-XXXXXXXX)
 *   for cc in gcc clang; do for opt in O0 O2; do
 *     $cc -std=c11 -$opt -g -Wall -Wextra -Werror -ffp-contract=off \
 *         -Iruntime/include -DBENCH_BUILD_TAG="\"$cc-$opt\"" \
 *         -o "$out/bench-$cc-$opt" tests/glm_wave2/mixer_perf_bench.c \
 *         runtime/src/mixer.c runtime/src/wavfile.c \
 *         runtime/src/audio_stub_adapters.c runtime/src/dispatch.c \
 *         runtime/src/cpu.c runtime/src/pe_image.c \
 *         runtime/src/address_space.c -pthread -lm
 *     nice -n 10 "$out/bench-$cc-$opt"
 *   done; done
 *
 * `--print-hashes` prints the computed FNV-1a constants instead of
 * checking them against the pins (regeneration aid; exits after printing).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "d2r/mixer.h"
#include "d2r/teb.h"
#include "d2r/wavfile.h"

/* ---- TEB fakes for dispatch.c (winshim stand-ins), exactly as the
 * shipped tests/claude_wave4/audio_stub_test.c ---------------------------- */
static _Thread_local d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb)
{
    d2r_teb *prev = fake_teb;
    fake_teb = teb;
    return prev;
}

#ifndef BENCH_BUILD_TAG
#define BENCH_BUILD_TAG "untagged"
#endif

/* ---- harness -------------------------------------------------------------- */
static int g_failures;
static int g_print_hashes;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)

static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double median_of(double *v, int n)
{
    qsort(v, (size_t)n, sizeof v[0], cmp_double);
    return v[n / 2];                       /* n odd: middle element */
}

/* 32-bit FNV-1a, same shape as the shipped audio/oracle hashes. */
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

/* Deterministic LCG (fixed seed): content is identical on every run,
 * platform and compiler. Wall-clock time is only the measurement. */
static uint32_t lcg_state = 0xC0FFEE42u;
static uint32_t lcg(void)
{
    lcg_state = lcg_state * 1103515245u + 12345u;
    return lcg_state >> 8;
}

/* Pinned content hashes (regenerate with --print-hashes; the pins only
 * hold for -ffp-contract=off builds, see the header comment). */
static const uint32_t PIN_HASH_PCM16_SAMPLES = 0x14442c01u;
static const uint32_t PIN_HASH_IMA_SAMPLES   = 0xd6b2db54u;
static const uint32_t PIN_HASH_RENDER_FLOAT  = 0xf1c7d043u;
static const uint32_t PIN_HASH_RENDER_S16    = 0x28d194a7u;

/* ---- authored sources (synthetic; no Blizzard bytes) ---------------------- */
#define STEREO_SRC_FRAMES 48000u              /* 1 s stereo at device rate */
#define MONO_SRC_FRAMES   22050u              /* 1 s mono, hostile layout  */
#define POOL              64u

static int16_t stereo_src[STEREO_SRC_FRAMES * 2];
static int16_t mono_src[MONO_SRC_FRAMES];

static void author_sources(void)
{
    uint32_t i;
    for (i = 0; i < STEREO_SRC_FRAMES; i++) {
        stereo_src[2 * i]     = (int16_t)(lcg() % 9000u - 4500);
        stereo_src[2 * i + 1] = (int16_t)(lcg() % 7000u - 3500);
    }
    for (i = 0; i < MONO_SRC_FRAMES; i++)
        mono_src[i] = (int16_t)(lcg() % 8000u - 4000);
}

/* Per-voice DirectSound-shaped controls, deterministic in the slot. */
static void voice_pattern(uint32_t i, int32_t *vol_cdb, int32_t *pan)
{
    *vol_cdb = -(int32_t)((i * 137u) % 2400u);         /* 0 .. -23.99 dB  */
    *pan = (int32_t)((i * 911u) % 8001u) - 4000;       /* -4000 .. +4000  */
}

typedef enum { VKIND_FRIENDLY = 0, VKIND_HOSTILE } vkind;

/* Infinite deterministic pull for stream voices: wraps the authored
 * source, so the ring-buffer path runs forever without retiring. */
typedef struct {
    const int16_t *buf;
    uint64_t total_frames;
    uint16_t channels;
    uint64_t pos;
} bench_stream;

static bench_stream g_streams[POOL];

static uint32_t bench_stream_read(void *user, int16_t *dst, uint32_t frames)
{
    bench_stream *s = user;
    uint32_t i;
    for (i = 0; i < frames; i++) {
        uint64_t f = s->pos % s->total_frames;
        if (s->channels == 2) {
            dst[2 * i]     = s->buf[2 * f];
            dst[2 * i + 1] = s->buf[2 * f + 1];
        } else {
            dst[i] = s->buf[f];
        }
        s->pos++;
    }
    return frames;                         /* never ends */
}

static int play_voices(d2r_mixer *m, vkind kind, uint32_t voices, int stream)
{
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v = 0;
    uint32_t i;

    for (i = 0; i < voices; i++) {
        int32_t vol, pan;
        voice_pattern(i, &vol, &pan);
        memset(&o, 0, sizeof o);
        o.volume_cdb = vol;
        o.pan = pan;
        o.loop_count = D2R_MIXER_LOOP_FOREVER;
        if (stream) {
            g_streams[i].buf = (kind == VKIND_FRIENDLY) ? stereo_src
                                                        : mono_src;
            g_streams[i].total_frames = (kind == VKIND_FRIENDLY)
                                            ? STEREO_SRC_FRAMES
                                            : MONO_SRC_FRAMES;
            g_streams[i].channels = (kind == VKIND_FRIENDLY) ? 2 : 1;
            g_streams[i].pos = 0;
            o.stream.read = bench_stream_read;
            o.stream.user = &g_streams[i];
            o.stream.channels = g_streams[i].channels;
            o.stream.sample_rate = (kind == VKIND_FRIENDLY) ? 48000u
                                                            : 22050u;
        } else if (kind == VKIND_FRIENDLY) {
            o.sample.samples = stereo_src;
            o.sample.frame_count = STEREO_SRC_FRAMES;
            o.sample.channels = 2;
            o.sample.sample_rate = 48000u;  /* rate-matched: frac = 0 */
        } else {
            o.sample.samples = mono_src;
            o.sample.frame_count = MONO_SRC_FRAMES;
            o.sample.channels = 1;
            o.sample.sample_rate = 22050u;  /* every frame resamples   */
        }
        if (d2r_mixer_play(m, &o, &v) != D2R_MIXER_OK || v == 0)
            return 0;
    }
    return 1;
}

/* ---- timed-pass core ------------------------------------------------------ */
static const char *kind_name(vkind k)
{
    return k == VKIND_FRIENDLY ? "friendly" : "hostile";
}

/* One mix pass, float or s16 device format. */
static void do_pass(d2r_mixer *m, void *out, uint32_t frames, int s16)
{
    if (s16)
        d2r_mixer_render_s16(m, (int16_t *)out, frames);
    else
        d2r_mixer_render(m, (float *)out, frames);
}

/* Calibration (target ~4 ms, bounded), one warmup batch, then the median
 * of K=7 timed runs; returns median microseconds per pass and stores the
 * passes-per-run actually used. */
static double bench_passes_us(d2r_mixer *m, void *out, uint32_t frames,
                              int s16, uint32_t *per_run_out)
{
    enum { RUNS = 7, CAL_CAP = 256 };
    const double target_us = 25000.0;      /* ~25 ms per timed run */
    double est, samples[RUNS];
    uint32_t per_run, p;
    int r;

    {
        uint32_t cal = 0;
        double t0 = now_sec();
        do {
            do_pass(m, out, frames, s16);
            cal++;
        } while (now_sec() - t0 < 0.004 && cal < CAL_CAP);
        est = (now_sec() - t0) * 1e6 / (double)cal;
    }
    per_run = (uint32_t)(target_us / (est > 0.0 ? est : 1.0) + 0.5);
    if (per_run < 4)
        per_run = 4;
    if (per_run > 4096)
        per_run = 4096;

    for (p = 0; p < per_run; p++)          /* warmup batch, untimed */
        do_pass(m, out, frames, s16);
    for (r = 0; r < RUNS; r++) {
        double t0 = now_sec();
        for (p = 0; p < per_run; p++)
            do_pass(m, out, frames, s16);
        samples[r] = (now_sec() - t0) * 1e6 / (double)per_run;
    }
    *per_run_out = per_run;
    return median_of(samples, RUNS);
}

/* suite=render|render_s16|render_stream result line; returns the output
 * frames/sec for the realtime floor gate. */
static double bench_render(vkind kind, uint32_t voices, uint32_t frames,
                           int s16, int stream)
{
    static float fout[1024 * D2R_MIXER_CHANNELS];
    static int16_t sout[1024 * D2R_MIXER_CHANNELS];
    void *out = s16 ? (void *)sout : (void *)fout;
    const char *suite = stream  ? "render_stream"
                        : (s16  ? "render_s16"
                                : "render");
    d2r_mixer *m = d2r_mixer_create(POOL);
    uint32_t per_run = 0;
    double med_us, fps;

    CHECK(m != NULL);
    if (m == NULL)
        return 0.0;
    CHECK(play_voices(m, kind, voices, stream));

    med_us = bench_passes_us(m, out, frames, s16, &per_run);
    fps = (double)per_run * (double)frames / (med_us * 1e-6);
    printf("result: suite=%s voices=%u frames=%u layout=%s runs=7 "
           "passes=%u median_us_per_pass=%.2f us_per_out_frame=%.4f "
           "out_frames_per_sec=%.0f voice_frames_per_sec=%.0f\n",
           suite, voices, frames, kind_name(kind), per_run, med_us,
           med_us / (double)frames, fps,
           fps * (double)voices);

    d2r_mixer_stop_all(m);
    do_pass(m, out, 64, s16);              /* retire pass */
    d2r_mixer_destroy(m);
    return fps;
}

/* ---- WAV fixture builders (authored bytes) -------------------------------- */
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

/* PCM16 stereo, 1 s at 48000 Hz, fmt + data only. */
static size_t build_wav_pcm16(uint8_t *buf, size_t cap)
{
    const uint32_t data_bytes = STEREO_SRC_FRAMES * 2u * 2u;
    size_t o = 0;
    uint32_t i;

    if (cap < 12u + 24u + 8u + data_bytes)
        return 0;
    memcpy(buf + o, "RIFF", 4); o += 4;
    put32(buf + o, 4u + 24u + 8u + data_bytes); o += 4;
    memcpy(buf + o, "WAVE", 4); o += 4;
    memcpy(buf + o, "fmt ", 4); o += 4;
    put32(buf + o, 16); o += 4;
    put16(buf + o, D2R_WAV_TAG_PCM); o += 2;
    put16(buf + o, 2); o += 2;
    put32(buf + o, 48000); o += 4;
    put32(buf + o, 48000u * 4u); o += 4;
    put16(buf + o, 4); o += 2;
    put16(buf + o, 16); o += 2;
    memcpy(buf + o, "data", 4); o += 4;
    put32(buf + o, data_bytes); o += 4;
    for (i = 0; i < STEREO_SRC_FRAMES * 2u; i++) {
        put16(buf + o, (uint16_t)stereo_src[i]);
        o += 2;
    }
    return o;
}

/* IMA ADPCM mono, 1 s at 22050 Hz: 44 blocks x 256 B; (256-4) body bytes
 * yield 2 mono frames each, plus 1 header frame = 505 frames/block. */
#define IMA_BLOCKS     44u
#define IMA_BLOCKALIGN 256u
#define IMA_FRAMES     (IMA_BLOCKS * ((IMA_BLOCKALIGN - 4u) * 2u + 1u))

static size_t build_wav_ima(uint8_t *buf, size_t cap)
{
    const uint32_t data_bytes = IMA_BLOCKS * IMA_BLOCKALIGN;
    size_t o = 0;
    uint32_t b, i;

    if (cap < 12u + 24u + 8u + data_bytes)
        return 0;
    memcpy(buf + o, "RIFF", 4); o += 4;
    put32(buf + o, 4u + 24u + 8u + data_bytes); o += 4;
    memcpy(buf + o, "WAVE", 4); o += 4;
    memcpy(buf + o, "fmt ", 4); o += 4;
    put32(buf + o, 16); o += 4;
    put16(buf + o, D2R_WAV_TAG_IMA); o += 2;
    put16(buf + o, 1); o += 2;
    put32(buf + o, 22050); o += 4;
    put32(buf + o, 11186); o += 4;         /* advisory byte rate */
    put16(buf + o, IMA_BLOCKALIGN); o += 2;
    put16(buf + o, 4); o += 2;
    memcpy(buf + o, "data", 4); o += 4;
    put32(buf + o, data_bytes); o += 4;
    for (b = 0; b < IMA_BLOCKS; b++) {
        put16(buf + o, (uint16_t)(b * 977u % 20000u - 10000u)); o += 2;
        buf[o++] = (uint8_t)(4u + b * 7u % 80u);   /* step index */
        buf[o++] = 0;                              /* reserved   */
        for (i = 4; i < IMA_BLOCKALIGN; i++)
            buf[o++] = (uint8_t)(lcg() & 0xFFu);
    }
    return o;
}

/* suite=parse result line; verifies frames/channels and the decoded
 * content hash against `pin`. Returns nothing; failures are counted. */
static void bench_parse(const char *kind, const uint8_t *buf, size_t n,
                        uint32_t want_frames, uint16_t want_ch,
                        uint32_t pin)
{
    enum { RUNS = 7 };
    const double target_us = 25000.0;
    d2r_wav *w = NULL;
    double est, samples[RUNS];
    uint32_t iters, i;
    int r;

    CHECK(d2r_wav_parse(buf, n, &w) == D2R_WAV_OK);
    CHECK(w != NULL);
    if (w == NULL)
        return;
    CHECK(w->frame_count == want_frames);
    CHECK(w->channels == want_ch);
    {
        uint32_t h = fnv1a(w->samples,
                           (size_t)w->frame_count * w->channels *
                               sizeof(int16_t));
        if (g_print_hashes)
            printf("content_hash_decode_%s: 0x%08x\n", kind, h);
        else if (h != pin) {
            printf("FAIL content_hash_decode_%s: got 0x%08x, "
                   "want 0x%08x\n", kind, h, pin);
            g_failures++;
        }
    }
    d2r_wav_free(w);

    {
        uint32_t cal = 0;
        double t0 = now_sec();
        do {
            d2r_wav *x = NULL;
            if (d2r_wav_parse(buf, n, &x) == D2R_WAV_OK)
                d2r_wav_free(x);
            cal++;
        } while (now_sec() - t0 < 0.004 && cal < 256);
        est = (now_sec() - t0) * 1e6 / (double)cal;
    }
    iters = (uint32_t)(target_us / (est > 0.0 ? est : 1.0) + 0.5);
    if (iters < 4)
        iters = 4;
    if (iters > 4096)
        iters = 4096;
    for (i = 0; i < iters; i++) {          /* warmup batch, untimed */
        d2r_wav *x = NULL;
        if (d2r_wav_parse(buf, n, &x) == D2R_WAV_OK)
            d2r_wav_free(x);
    }
    for (r = 0; r < RUNS; r++) {
        double t0 = now_sec();
        for (i = 0; i < iters; i++) {
            d2r_wav *x = NULL;
            if (d2r_wav_parse(buf, n, &x) == D2R_WAV_OK)
                d2r_wav_free(x);
        }
        samples[r] = (now_sec() - t0) * 1e6 / (double)iters;
    }
    {
        double med = median_of(samples, RUNS);
        double mbps = (double)n * (double)iters / 1e6 / (med * 1e-6);
        printf("result: suite=parse kind=%s runs=7 parses=%u "
               "median_us_per_parse=%.2f parse_input_mb_per_sec=%.1f\n",
               kind, iters, med, mbps);
    }
}

/* ---- reference composition: pinned content -------------------------------- */
#define REF_PASSES 64u
#define REF_FRAMES 480u

static float ref_pcm[REF_PASSES * REF_FRAMES * D2R_MIXER_CHANNELS];
static int16_t ref_s16[REF_FRAMES * D2R_MIXER_CHANNELS];

static void reference_render(void)
{
    d2r_mixer *m = d2r_mixer_create(16);
    uint32_t p;

    CHECK(m != NULL);
    if (m == NULL)
        return;
    CHECK(d2r_mixer_set_master(m, -600) == D2R_MIXER_OK);
    CHECK(play_voices(m, VKIND_FRIENDLY, 8, 0));
    CHECK(play_voices(m, VKIND_HOSTILE, 8, 0));
    for (p = 0; p < REF_PASSES; p++)
        d2r_mixer_render(m,
                         ref_pcm + (size_t)p * REF_FRAMES *
                                       D2R_MIXER_CHANNELS,
                         REF_FRAMES);
    d2r_mixer_render_s16(m, ref_s16, REF_FRAMES);
    d2r_mixer_destroy(m);

    if (g_print_hashes) {
        printf("content_hash_render_float: 0x%08x\n",
               fnv1a(ref_pcm, sizeof ref_pcm));
        printf("content_hash_render_s16: 0x%08x\n",
               fnv1a(ref_s16, sizeof ref_s16));
    } else {
        uint32_t hf = fnv1a(ref_pcm, sizeof ref_pcm);
        uint32_t hs = fnv1a(ref_s16, sizeof ref_s16);
        if (hf != PIN_HASH_RENDER_FLOAT) {
            printf("FAIL content_hash_render_float: got 0x%08x, "
                   "want 0x%08x (output changed)\n", hf,
                   PIN_HASH_RENDER_FLOAT);
            g_failures++;
        }
        if (hs != PIN_HASH_RENDER_S16) {
            printf("FAIL content_hash_render_s16: got 0x%08x, "
                   "want 0x%08x (output changed)\n", hs,
                   PIN_HASH_RENDER_S16);
            g_failures++;
        }
    }
}

/* ---- host fingerprint ------------------------------------------------------ */
static void print_first_line(const char *path, const char *key)
{
    FILE *f = fopen(path, "r");
    char line[256];
    if (f == NULL) {
        printf("%s: unreadable\n", key);
        return;
    }
    if (fgets(line, sizeof line, f) == NULL) {
        printf("%s: unreadable\n", key);
        fclose(f);
        return;
    }
    fclose(f);
    line[strcspn(line, "\r\n")] = 0;
    printf("%s: %s\n", key, line);
}

/* device-tree model, else /proc/cpuinfo "model name", else cpu part. */
static void print_cpu_model(void)
{
    FILE *f;
    char line[512];

    f = fopen("/proc/device-tree/model", "r");
    if (f != NULL) {
        char model[192];
        size_t n = fread(model, 1, sizeof model - 1, f);
        fclose(f);
        while (n > 0 && (model[n - 1] == '\0' || model[n - 1] < 32))
            n--;                           /* strip property NUL padding */
        model[n] = 0;
        if (n > 0) {
            printf("host_cpu_model: %s\n", model);
            return;
        }
    }
    f = fopen("/proc/cpuinfo", "r");
    if (f != NULL) {
        while (fgets(line, sizeof line, f) != NULL) {
            if (strncmp(line, "model name", 10) == 0) {
                char *c = strchr(line, ':');
                if (c != NULL) {
                    c++;
                    while (*c == ' ' || *c == '\t')
                        c++;
                    line[strcspn(line, "\r\n")] = 0;
                    printf("host_cpu_model: %s\n", c);
                    fclose(f);
                    return;
                }
            }
        }
        fclose(f);
    }
    printf("host_cpu_model: unreadable\n");
}

static void print_cpu_part(void)
{
    FILE *f = fopen("/proc/cpuinfo", "r");
    char line[512];
    int found = 0;

    if (f != NULL) {
        while (fgets(line, sizeof line, f) != NULL) {
            if (strncmp(line, "CPU part", 8) == 0) {
                char part[64] = "?";
                char *c = strchr(line, ':');
                if (c != NULL)
                    sscanf(c + 1, "%63s", part);
                printf("host_cpu_part: %s\n", part);
                found = 1;
                break;
            }
        }
        fclose(f);
    }
    if (!found)
        printf("host_cpu_part: unreadable\n");
}

static void print_host(void)
{
    print_cpu_model();
    print_cpu_part();
    print_first_line("/sys/devices/system/cpu/cpu0/cpufreq/"
                     "scaling_governor", "host_governor");
#if defined(__clang__)
    printf("host_compiler: clang %s\n", __clang_version__);
#else
    printf("host_compiler: gcc %s\n", __VERSION__);
#endif
    printf("host_build_tag: %s\n", BENCH_BUILD_TAG);
    printf("host_flags_note: timed by -ffp-contract=off for pin "
           "stability; opt level is in host_build_tag\n");
    printf("host_link_set: mixer.c wavfile.c audio_stub_adapters.c "
           "dispatch.c cpu.c pe_image.c address_space.c -pthread -lm\n");
    printf("method: runs=7(warmup=1,median) calibration=per-config "
           "clock=CLOCK_MONOTONIC inputs=authored-fixed-seed\n");
}

/* ---- main ------------------------------------------------------------------ */
int main(int argc, char **argv)
{
    static uint8_t pcm_wav[192064], ima_wav[11320];
    size_t pcm_n, ima_n;
    int floor_fail = 0;
    double fps;

    g_print_hashes = argc > 1 && strcmp(argv[1], "--print-hashes") == 0;
    alarm(120);   /* bounded: a stuck lane must fail loudly, not hang */

    puts("== glm2-mixer-perf-bench ==");
    print_host();

    author_sources();
    pcm_n = build_wav_pcm16(pcm_wav, sizeof pcm_wav);
    ima_n = build_wav_ima(ima_wav, sizeof ima_wav);
    CHECK(pcm_n > 44 && ima_n > 44);
    if (pcm_n == 0 || ima_n == 0)
        return 1;

    /* Content pins first: a wrong-content run is invalid as a baseline. */
    bench_parse("pcm16_stereo_48000_1s", pcm_wav, pcm_n,
                STEREO_SRC_FRAMES, 2, PIN_HASH_PCM16_SAMPLES);
    bench_parse("ima_mono_22050_1s", ima_wav, ima_n,
                IMA_FRAMES, 1, PIN_HASH_IMA_SAMPLES);
    reference_render();
    if (g_print_hashes) {
        printf("content_hash_print_mode: yes (pins not checked)\n");
        return 0;
    }
    printf("content_hash_pin: %s (float=%08x s16=%08x pcm16=%08x "
           "ima=%08x)\n",
           g_failures == 0 ? "PASS" : "FAIL", PIN_HASH_RENDER_FLOAT,
           PIN_HASH_RENDER_S16, PIN_HASH_PCM16_SAMPLES,
           PIN_HASH_IMA_SAMPLES);

    /* Render grid: 4 voice counts x 2 block sizes x 2 layouts. */
    {
        static const uint32_t VOICES[4] = { 1, 4, 16, 32 };
        static const uint32_t FRAMES[2] = { 240, 1024 };
        int k, vi, fi;
        for (k = 0; k < 2; k++) {
            vkind kind = (k == 0) ? VKIND_FRIENDLY : VKIND_HOSTILE;
            for (vi = 0; vi < 4; vi++) {
                for (fi = 0; fi < 2; fi++) {
                    fps = bench_render(kind, VOICES[vi], FRAMES[fi], 0, 0);
                    if (fps <= 48000.0)
                        floor_fail = 1;    /* realtime bar */
                }
            }
        }
    }

    /* Device-format and streaming paths (production shapes). */
    fps = bench_render(VKIND_FRIENDLY, 16, 480, 1, 0);
    if (fps <= 48000.0)
        floor_fail = 1;
    fps = bench_render(VKIND_HOSTILE, 16, 480, 1, 0);
    if (fps <= 48000.0)
        floor_fail = 1;
    fps = bench_render(VKIND_FRIENDLY, 8, 480, 0, 1);
    if (fps <= 48000.0)
        floor_fail = 1;
    fps = bench_render(VKIND_HOSTILE, 8, 480, 0, 1);
    if (fps <= 48000.0)
        floor_fail = 1;

    if (g_failures != 0 || floor_fail) {
        if (floor_fail && g_failures == 0)
            printf("FAIL realtime floor: a config rendered slower than "
                   "48000 frames/s\n");
        printf("bench: FAIL (%d failures)\n", g_failures + floor_fail);
        return 1;
    }
    printf("bench: PASS (22 result lines, content pins hold, all "
           "configs above the 48000 frames/s realtime floor)\n");
    return 0;
}
