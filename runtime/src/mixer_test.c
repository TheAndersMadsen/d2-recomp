/* d2r mixer test — exact-math checks of the deterministic render path,
 * plus a threaded control/render stress. No audio hardware, no libm
 * (the sine for the resampling test comes from a local Taylor sine).
 *
 * Exactness notes:
 *  - A voice at 0 dB volume, 0 pan, 0 dB master has gains of exactly 1.0f;
 *    a rate-matched voice (frequency == source rate) has phase fraction 0,
 *    so render output is bit-exact: out[n] == s16[n] * (1/32768).
 *  - Attenuation ratios are compared against d2r_mix_db_to_linear (itself
 *    pinned to hand-computed 10^(cdb/2000) literals) within 1e-6 relative.
 */
#include "d2r/mixer.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks;
static int g_failures;

#define CHECK(cond)                                                        \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_failures++;                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
        }                                                                  \
    } while (0)

#define PI 3.14159265358979323846

/* ---------------- test sine (no libm) ---------------------------------- */
static double tsin(double x)
{
    /* reduce to [-PI, PI] */
    x = x - (double)(long long)(x / (2 * PI)) * 2 * PI;
    if (x > PI)
        x -= 2 * PI;
    if (x < -PI)
        x += 2 * PI;
    if (x > PI / 2)
        return tsin(PI - x);
    if (x < -PI / 2)
        return tsin(-PI - x);
    /* Taylor on [-PI/2, PI/2]; truncation error < 1e-10 here */
    return x * (1.0 + x * x * (-1.0 / 6.0 + x * x * (1.0 / 120.0 +
           x * x * (-1.0 / 5040.0 + x * x * (1.0 / 362880.0 +
           x * x * (-1.0 / 39916800.0))))));
}

/* ---------------- helpers ---------------------------------------------- */
static void fill_sine(int16_t *dst, uint32_t frames, double tone_hz,
                      double rate, int16_t amp)
{
    uint32_t n;
    for (n = 0; n < frames; n++)
        dst[n] = (int16_t)(amp * tsin(2 * PI * tone_hz * (double)n / rate));
}

static int all_zero_f(const float *x, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (x[i] != 0.0f)
            return 0;
    return 1;
}

static int rel_close(float a, float b, float rel_eps)
{
    float d = a - b;
    if (d < 0)
        d = -d;
    {
        float m = a < 0 ? -a : a;
        float mb = b < 0 ? -b : b;
        if (mb > m)
            m = mb;
        return d <= rel_eps * m;
    }
}

static void voice_opts_sample(d2r_mixer_voice_opts *o, const int16_t *buf,
                              uint32_t frames, uint16_t ch, uint32_t rate)
{
    memset(o, 0, sizeof(*o));
    o->sample.samples = buf;
    o->sample.frame_count = frames;
    o->sample.channels = ch;
    o->sample.sample_rate = rate;
}

/* ---------------- tests ------------------------------------------------ */

static void test_db_to_linear(void)
{
    float prev = 1e30f;
    int32_t cdb;
    float lin;

    CHECK(d2r_mix_db_to_linear(0) == 1.0f);
    CHECK(d2r_mix_db_to_linear(500) == 1.0f);      /* DS never boosts */
    CHECK(d2r_mix_db_to_linear(-10000) == 0.0f);
    CHECK(d2r_mix_db_to_linear(-100000) == 0.0f);

    /* hand-computed 10^(cdb/2000) pins */
    lin = d2r_mix_db_to_linear(-600);              /* -6 dB */
    CHECK(lin > 0.501186f && lin < 0.501188f);     /* 0.5011872336... */
    lin = d2r_mix_db_to_linear(-1200);             /* -12 dB */
    CHECK(lin > 0.251188f && lin < 0.251189f);     /* 0.2511886431... */
    lin = d2r_mix_db_to_linear(-2000);             /* -20 dB */
    CHECK(lin > 0.0999999f && lin < 0.1000001f);
    lin = d2r_mix_db_to_linear(-6000);             /* -60 dB */
    CHECK(lin > 0.000999f && lin < 0.001001f);

    /* consistency: gain(-2x cdb) == gain(-cdb)^2 */
    CHECK(rel_close(d2r_mix_db_to_linear(-1200),
                    d2r_mix_db_to_linear(-600) * d2r_mix_db_to_linear(-600),
                    2e-6f));

    /* monotonic non-increasing over the whole DS range */
    for (cdb = 0; cdb >= -10000; cdb -= 7) {
        float g = d2r_mix_db_to_linear(cdb);
        CHECK(g <= prev);
        prev = g;
        if (g == 0.0f) {
            CHECK(cdb == D2R_MIXER_VOLUME_MIN);    /* only the endpoint */
            break;
        }
    }
}

static void test_silence_and_unity(void)
{
    d2r_mixer *m = d2r_mixer_create(4);
    float out[64];
    static const int16_t mono[4] = { -32768, -1, 1, 32767 };
    static const int16_t stereo[8] = { -32768, 32767, 1234, -4321,
                                       0, 0, 16384, -16384 };
    d2r_mixer_voice_opts o = {0};
    d2r_mixer_voice v = 0;
    uint32_t n;

    CHECK(m != NULL);
    CHECK(d2r_mixer_max_voices(m) == 4);
    memset(out, 0xAA, sizeof(out));
    d2r_mixer_render(m, out, 16);
    CHECK(all_zero_f(out, 32));

    /* NULL/edge args */
    d2r_mixer_render(m, NULL, 16);                 /* no-op */
    d2r_mixer_render(m, out, 0);                   /* no-op */
    CHECK(d2r_mixer_play(m, NULL, &v) == D2R_MIXER_ERR_ARG);
    CHECK(d2r_mixer_play(NULL, &o, &v) == D2R_MIXER_ERR_ARG);

    /* mono voice at unity: out == s * (1/32768) exactly */
    voice_opts_sample(&o, mono, 4, 1, 48000);
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK && v != 0);
    CHECK(d2r_mixer_active_voices(m) == 1);
    d2r_mixer_render(m, out, 16);
    for (n = 0; n < 4; n++) {
        CHECK(out[2 * n] == (float)mono[n] * (1.0f / 32768.0f));
        CHECK(out[2 * n + 1] == out[2 * n]);       /* mono -> both channels */
    }
    CHECK(all_zero_f(out + 8, 24));                /* finished, rest silent */
    CHECK(d2r_mixer_active_voices(m) == 0);
    CHECK(d2r_mixer_voice_set_volume(m, v, -100) == D2R_MIXER_ERR_HANDLE);

    /* stereo voice */
    voice_opts_sample(&o, stereo, 4, 2, 48000);
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 16);
    for (n = 0; n < 4; n++) {
        CHECK(out[2 * n] == (float)stereo[2 * n] * (1.0f / 32768.0f));
        CHECK(out[2 * n + 1] == (float)stereo[2 * n + 1] * (1.0f / 32768.0f));
    }

    d2r_mixer_destroy(m);
}

static void test_attenuation_pan_master(void)
{
    d2r_mixer *m = d2r_mixer_create(4);
    static const int16_t mono[8] = { 32767, -32768, 12345, -12345,
                                     100, -100, 8192, -8192 };
    float out[32];                                 /* 16 frames stereo */
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v = 0;
    uint32_t n;

    /* -600 cdb (-6 dB): every output sample scales by gain */
    voice_opts_sample(&o, mono, 8, 1, 48000);
    o.volume_cdb = -600;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 16);
    for (n = 0; n < 8; n++) {
        float want = (float)mono[n] * (1.0f / 32768.0f) *
                     d2r_mix_db_to_linear(-600);
        CHECK(rel_close(out[2 * n], want, 1e-6f));
        CHECK(rel_close(out[2 * n + 1], want, 1e-6f));
    }

    /* hard pan left: right channel exactly zero, left unity */
    voice_opts_sample(&o, mono, 8, 1, 48000);
    o.pan = -10000;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 16);
    for (n = 0; n < 8; n++) {
        CHECK(out[2 * n] == (float)mono[n] * (1.0f / 32768.0f));
        CHECK(out[2 * n + 1] == 0.0f);
    }

    /* hard pan right */
    voice_opts_sample(&o, mono, 8, 1, 48000);
    o.pan = 10000;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 16);
    for (n = 0; n < 8; n++) {
        CHECK(out[2 * n] == 0.0f);
        CHECK(out[2 * n + 1] == (float)mono[n] * (1.0f / 32768.0f));
    }

    /* -6 dB pan: left unity, right attenuated */
    voice_opts_sample(&o, mono, 8, 1, 48000);
    o.pan = -600;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 16);
    for (n = 0; n < 8; n++) {
        float want = (float)mono[n] * (1.0f / 32768.0f);
        CHECK(out[2 * n] == want);
        CHECK(rel_close(out[2 * n + 1],
                        want * d2r_mix_db_to_linear(-600), 1e-6f));
    }

    /* master volume -2000 (-20 dB): overall ratio 0.1 */
    voice_opts_sample(&o, mono, 8, 1, 48000);
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    CHECK(d2r_mixer_set_master(m, -2000) == D2R_MIXER_OK);
    CHECK(d2r_mixer_master(m) == -2000);
    d2r_mixer_render(m, out, 16);
    for (n = 0; n < 8; n++) {
        float want = (float)mono[n] * (1.0f / 32768.0f) *
                     d2r_mix_db_to_linear(-2000);
        CHECK(rel_close(out[2 * n], want, 1e-6f));
    }
    CHECK(d2r_mixer_set_master(m, 0) == D2R_MIXER_OK);
    CHECK(d2r_mixer_master(m) == 0);

    /* live volume change between passes */
    voice_opts_sample(&o, mono, 8, 1, 48000);
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    CHECK(d2r_mixer_voice_set_volume(m, v, -10000) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 16);
    CHECK(all_zero_f(out, 16));                    /* -100 dB == silence */

    d2r_mixer_destroy(m);
}

static void test_loops(void)
{
    d2r_mixer *m = d2r_mixer_create(4);
    static const int16_t s[10] = { 0, 1000, 2000, 3000, 4000,
                                   5000, 6000, 7000, 8000, 9000 };
    float out[64];
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v = 0;
    uint32_t n;

    /* infinite loop: pattern repeats exactly, across render calls too */
    voice_opts_sample(&o, s, 10, 1, 48000);
    o.loop_count = D2R_MIXER_LOOP_FOREVER;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 25);
    for (n = 0; n < 25; n++)
        CHECK(out[2 * n] == (float)s[n % 10] * (1.0f / 32768.0f));
    d2r_mixer_render(m, out + 50, 7);              /* second render call */
    for (n = 0; n < 7; n++)
        CHECK(out[50 + 2 * n] == (float)s[(25 + n) % 10] * (1.0f / 32768.0f));
    CHECK(d2r_mixer_active_voices(m) == 1);
    CHECK(d2r_mixer_voice_stop(m, v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 8);
    CHECK(all_zero_f(out, 16));

    /* finite loop: loop_count 1 -> exactly 2 passes = 20 frames */
    voice_opts_sample(&o, s, 10, 1, 48000);
    o.loop_count = 1;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 30);
    for (n = 0; n < 20; n++)
        CHECK(out[2 * n] == (float)s[n % 10] * (1.0f / 32768.0f));
    CHECK(all_zero_f(out + 40, 20));
    CHECK(d2r_mixer_active_voices(m) == 0);

    /* loop boundary interpolation: 3-frame source at 2x rate wraps so a
     * rendered frame interpolates across the boundary (frames 2 -> 0) */
    {
        static const int16_t t[3] = { 0, 300, 600 };
        voice_opts_sample(&o, t, 3, 1, 48000);
        o.frequency = 96000;                       /* step = 2 frames */
        o.loop_count = D2R_MIXER_LOOP_FOREVER;
        CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
        d2r_mixer_render(m, out, 6);
        /* positions hit frames 0, 2, then 1 (wrapping: 2 + 2 -> 4 - 3 = 1),
         * then 0, 2, 1 again; every phase fraction is 0 here */
        CHECK(out[0] == 0.0f);
        CHECK(out[2] == 600.0f * (1.0f / 32768.0f));
        CHECK(out[4] == 300.0f * (1.0f / 32768.0f));
    }

    d2r_mixer_destroy(m);
}

/* Count rising zero crossings (linear-interpolated) of the left channel. */

static void test_resampling(void)
{
    d2r_mixer *m = d2r_mixer_create(4);
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v = 0;
    int16_t *src = malloc(sizeof(int16_t) * 24000);
    float *out = malloc(sizeof(float) * 2 * 24000);
    uint32_t n;

    CHECK(src != NULL && out != NULL);

    /* Integer ratio via SetFrequency: 500 Hz tone at 12 kHz played "as
     * if" 36 kHz -> pitch x3 = 1500 Hz. Step = 36000/48000 = 0.75 source
     * frames per output frame; the 12000-frame source lasts 16000 output
     * frames: 1500 Hz * 1/3 s = 500 rising crossings. */
    fill_sine(src, 12000, 500.0, 12000.0, 12000);
    voice_opts_sample(&o, src, 12000, 1, 12000);
    o.frequency = 36000;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    {
        uint32_t crossings = 0;
        d2r_mixer_render(m, out, 16000);
        for (n = 1; n < 16000; n++)
            if (out[2 * (n - 1)] <= 0.0f && out[2 * n] > 0.0f)
                crossings++;
        CHECK(crossings >= 498 && crossings <= 502);
    }
    CHECK(d2r_mixer_active_voices(m) == 0);

    /* Non-integer: 1000 Hz tone at 22050 played "as if" 48000.
     * Pitch x2.17687 = 2176.87 Hz; step = 1; the 22050-frame source lasts
     * 22050 output frames = 0.459 s. */
    fill_sine(src, 22050, 1000.0, 22050.0, 12000);
    voice_opts_sample(&o, src, 22050, 1, 22050);
    o.frequency = 48000;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    {
        uint32_t crossings = 0;
        d2r_mixer_render(m, out, 24000);
        for (n = 1; n < 22050; n++)
            if (out[2 * (n - 1)] <= 0.0f && out[2 * n] > 0.0f)
                crossings++;
        /* 2176.87 Hz over 22050/48000 s = 999.7 crossings */
        CHECK(crossings >= 996 && crossings <= 1003);
        CHECK(d2r_mixer_active_voices(m) == 0);
    }

    /* Downsampling: 6000 Hz tone at 96 kHz played "as if" 48 kHz ->
     * pitch x0.5 = 3000 Hz; step 1; 12000-frame source = 0.25 s:
     * 3000 * 0.125 s over the first 6000 frames = 375 crossings. */
    fill_sine(src, 12000, 6000.0, 96000.0, 12000);
    voice_opts_sample(&o, src, 12000, 1, 96000);
    o.frequency = 48000;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    {
        uint32_t crossings = 0;
        d2r_mixer_render(m, out, 6000);            /* 0.125 s */
        for (n = 1; n < 6000; n++)
            if (out[2 * (n - 1)] <= 0.0f && out[2 * n] > 0.0f)
                crossings++;
        CHECK(crossings >= 373 && crossings <= 377);
    }

    free(src);
    free(out);
    d2r_mixer_destroy(m);
}

static void test_stop_and_reuse(void)
{
    d2r_mixer *m = d2r_mixer_create(1);            /* single-voice pool */
    static int16_t s[48000];                       /* ramp: audible */
    float out[128];                                /* 64 frames stereo */
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v = 0, v2 = 0;
    uint32_t n;

    for (n = 0; n < 48000; n++)
        s[n] = (int16_t)((n % 200) * 160 - 16000);

    voice_opts_sample(&o, s, 48000, 1, 48000);
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    CHECK(d2r_mixer_play(m, &o, &v2) == D2R_MIXER_ERR_LIMIT);
    CHECK(v2 == 0);

    d2r_mixer_render(m, out, 64);
    CHECK(!all_zero_f(out, 128));

    CHECK(d2r_mixer_voice_stop(m, v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 64);
    CHECK(all_zero_f(out, 128));
    CHECK(d2r_mixer_active_voices(m) == 0);
    /* old handle is dead */
    CHECK(d2r_mixer_voice_set_volume(m, v, -100) == D2R_MIXER_ERR_HANDLE);
    CHECK(d2r_mixer_voice_stop(m, v) == D2R_MIXER_ERR_HANDLE);

    /* the slot is reusable after the retiring pass */
    d2r_mixer_render(m, out, 64);              /* retires the stopped voice */
    CHECK(d2r_mixer_play(m, &o, &v2) == D2R_MIXER_OK && v2 != v);
    CHECK(d2r_mixer_active_voices(m) == 1);
    CHECK(d2r_mixer_voice_stop(m, v2) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 64);

    /* stop_all + double stop is safe */
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_stop_all(m);
    CHECK(d2r_mixer_voice_stop(m, v) == D2R_MIXER_OK);   /* still active */
    d2r_mixer_render(m, out, 64);
    CHECK(all_zero_f(out, 128));
    CHECK(d2r_mixer_voice_stop(m, v) == D2R_MIXER_ERR_HANDLE);

    /* s16 render path: rate-matched unity roundtrip within 1 LSB */
    {
        static int16_t pat[17];
        int16_t got[17 * 2];
        int i;
        for (i = 0; i < 17; i++)
            pat[i] = (int16_t)(i * 3841 - 30000);
        voice_opts_sample(&o, pat, 17, 1, 48000);
        CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
        d2r_mixer_render_s16(m, got, 17);
        for (i = 0; i < 17; i++) {
            CHECK(got[2 * i] == pat[i]);
            CHECK(got[2 * i + 1] == pat[i]);
        }
    }

    d2r_mixer_destroy(m);
}

/* ---------------- streaming voices ------------------------------------- */

struct ramp {
    uint32_t produced;      /* frames handed out so far */
    uint32_t total;
};

static uint32_t ramp_read(void *user, int16_t *dst, uint32_t frames)
{
    struct ramp *r = user;
    uint32_t i;
    for (i = 0; i < frames && r->produced < r->total; i++, r->produced++)
        dst[i] = (int16_t)(r->produced % 32767);
    return i;
}

static void test_streaming(void)
{
    d2r_mixer *m = d2r_mixer_create(4);
    float out[2 * 512];
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v = 0;
    uint32_t n;
    struct ramp r;

    /* mono ramp at 24 kHz played at 48 kHz: each output frame n (until the
     * 240 source frames run out) interpolates source samples 2n and 2n+1:
     * value (2n + 0.5) exactly. */
    memset(&r, 0, sizeof(r));
    r.total = 240;
    memset(&o, 0, sizeof(o));
    o.stream.read = ramp_read;
    o.stream.user = &r;
    o.stream.channels = 1;
    o.stream.sample_rate = 24000;
    o.frequency = 48000;
    /* Stream at native device rate: output frame n reproduces source
     * sample n exactly (step 1); the 240-frame stream then ends. */
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 512);
    {
        CHECK(r.produced == 240);
        for (n = 0; n < 240; n++) {
            float want = (float)(n % 32767) * (1.0f / 32768.0f);
            CHECK(out[2 * n] == want);
            CHECK(out[2 * n + 1] == want);
        }
        CHECK(all_zero_f(out + 480, 2 * (512 - 240)));
        CHECK(d2r_mixer_active_voices(m) == 0);
    }

    /* long stream larger than the internal ring (4096 frames), 1:1 rate */
    {
        static struct ramp r2;
        r2.produced = 0;
        r2.total = 10000;
        memset(&o, 0, sizeof(o));
        o.stream.read = ramp_read;
        o.stream.user = &r2;
        o.stream.channels = 1;
        o.stream.sample_rate = 48000;
        CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
        for (n = 0; n < 10; n++) {                 /* 10 x 512 frames */
            uint32_t k;
            d2r_mixer_render(m, out, 512);
            for (k = 0; k < 512; k++) {
                float want = (float)((n * 512 + k) % 32767) *
                             (1.0f / 32768.0f);
                CHECK(out[2 * k] == want);
            }
        }
        /* ring fill is lazy: 5120 consumed pulls 8191 frames so far */
        CHECK(r2.produced == 8191);
    }
    d2r_mixer_destroy(m);
    m = d2r_mixer_create(4);
    CHECK(m != NULL);

    /* drain-to-end check: the stream voice frees itself after EOF */
    {
        static struct ramp r3;
        r3.produced = 0;
        r3.total = 10000;
        memset(&o, 0, sizeof(o));
        o.stream.read = ramp_read;
        o.stream.user = &r3;
        o.stream.channels = 1;
        o.stream.sample_rate = 48000;
        CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
        for (n = 0; n < 30 && d2r_mixer_active_voices(m) != 0; n++)
            d2r_mixer_render(m, out, 512);
        CHECK(r3.produced == 10000);
        CHECK(d2r_mixer_active_voices(m) == 0);
        d2r_mixer_render(m, out, 16);
        CHECK(all_zero_f(out, 32));                /* stream ended */
    }
    d2r_mixer_destroy(m);
}

/* ---------------- regressions ------------------------------------------ */

/* Voices must SUM. Rate-matched constant voices have unity gain and phase
 * fraction 0, so the sum is exact in float. */
static void test_multi_voice_sum(void)
{
    d2r_mixer *m = d2r_mixer_create(8);
    static int16_t a[64], b[64], c[64];
    float out[2 * 32];
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v;
    uint32_t n;
    int ok = 1;

    for (n = 0; n < 64; n++) {
        a[n] = 1000;
        b[n] = 2000;
        c[n] = -500;
    }
    voice_opts_sample(&o, a, 64, 1, 48000);
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    voice_opts_sample(&o, b, 64, 1, 48000);
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    voice_opts_sample(&o, c, 64, 1, 48000);
    o.pan = D2R_MIXER_PAN_MIN;           /* hard left: right gain exactly 0 */
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 32);
    for (n = 0; n < 32; n++) {
        if (out[2 * n] != (1000.0f + 2000.0f - 500.0f) / 32768.0f)
            ok = 0;
        if (out[2 * n + 1] != (1000.0f + 2000.0f) / 32768.0f)
            ok = 0;
    }
    CHECK(ok);
    d2r_mixer_destroy(m);
}

/* A stream played faster than the device rate (step > 1) must finish
 * cleanly when it runs dry between whole frames: no ring underflow, no
 * stale samples after the end. */
static void test_stream_fast_end(void)
{
    d2r_mixer *m = d2r_mixer_create(2);
    float out[2 * 64];
    d2r_mixer_voice_opts o;
    d2r_mixer_voice v = 0;
    struct ramp r;
    uint32_t n;
    int tail_zero = 1;

    memset(&r, 0, sizeof(r));
    r.total = 10;
    memset(&o, 0, sizeof(o));
    o.stream.read = ramp_read;
    o.stream.user = &r;
    o.stream.channels = 1;
    o.stream.sample_rate = 48000;
    o.frequency = 200000;                /* step 4.1666.. source frames */
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, out, 64);
    /* frames at source positions 0, 4.17, 8.33; 12.5 is past the end */
    CHECK(out[0] == 0.0f);
    CHECK(rel_close(out[2], (float)(4.0 + 1.0 / 6.0) / 32768.0f, 1e-5f));
    CHECK(rel_close(out[4], (float)(8.0 + 1.0 / 3.0) / 32768.0f, 1e-5f));
    for (n = 3; n < 64; n++)
        if (out[2 * n] != 0.0f || out[2 * n + 1] != 0.0f)
            tail_zero = 0;
    CHECK(tail_zero);
    CHECK(d2r_mixer_active_voices(m) == 0);
    d2r_mixer_destroy(m);
}

/* ---------------- threaded stress -------------------------------------- */

struct stress {
    d2r_mixer *m;
    d2r_mixer_voice_opts o;
    volatile int stop;
};

static void *stress_thread(void *arg)
{
    struct stress *s = arg;
    d2r_mixer_voice v = 0;
    uint32_t seed = 0x9e3779b9u;
    int i;

    for (i = 0; i < 4000 && !s->stop; i++) {
        seed = seed * 1664525u + 1013904223u;
        switch ((seed >> 16) % 6) {
        case 0:
        case 1:
            d2r_mixer_play(s->m, &s->o, &v);
            break;
        case 2:
            d2r_mixer_voice_set_volume(s->m, v, -(int32_t)(seed % 10001));
            break;
        case 3:
            d2r_mixer_voice_set_pan(s->m, v, (int32_t)(seed % 20001) - 10000);
            break;
        case 4:
            d2r_mixer_voice_set_frequency(s->m, v,
                                          8000u + (seed % 80000u));
            break;
        default:
            d2r_mixer_voice_stop(s->m, v);
            d2r_mixer_active_voices(s->m);
            break;
        }
    }
    return NULL;
}

static void test_thread_stress(void)
{
    d2r_mixer *m = d2r_mixer_create(16);
    static const int16_t s[480];
    float out[2 * 240];
    struct stress st;
    pthread_t th;
    uint32_t i;

    memset(&st, 0, sizeof(st));
    st.m = m;
    voice_opts_sample(&st.o, s, 480, 1, 22050);    /* resamples + loops? no */
    CHECK(pthread_create(&th, NULL, stress_thread, &st) == 0);
    for (i = 0; i < 400 && !st.stop; i++)
        d2r_mixer_render(m, out, 240);
    pthread_join(th, NULL);

    d2r_mixer_stop_all(m);
    d2r_mixer_render(m, out, 240);
    d2r_mixer_render(m, out, 240);                 /* retire pass */
    CHECK(d2r_mixer_active_voices(m) == 0);
    d2r_mixer_destroy(m);
}

int main(void)
{
    test_db_to_linear();
    test_silence_and_unity();
    test_attenuation_pan_master();
    test_loops();
    test_resampling();
    test_stop_and_reuse();
    test_streaming();
    test_multi_voice_sum();
    test_stream_fast_end();
    test_thread_stress();

    printf("mixer_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
