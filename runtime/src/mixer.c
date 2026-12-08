/* d2r/mixer.c — deterministic software audio mixer. See d2r/mixer.h.
 *
 * Design notes:
 *
 * Locking. One atomic_flag spinlock per mixer guards every control-domain
 * field (state, generation, volume/pan/frequency, stop request, slot
 * allocation). Sections copy a handful of words. The render pass
 * snapshots parameters under the lock, then mixes outside it. Voice
 * retirement (FREE + generation bump + stream-ring release) happens only
 * on the render thread, at the end of the pass that finished the voice,
 * so the render thread owns the stream-ring buffer's lifetime and no
 * control call can free memory that is being mixed.
 *
 * Position math. Voice position is a 32.32 fixed-point source-frame
 * counter; step = (frequency << 32) / source_rate. Interpolation is
 * linear between floor(pos) and floor(pos)+1 (with wrap for looping
 * voices, clamp at the last frame for finishing voices).
 *
 * dB math. d2r_mix_db_to_linear is libm-free on purpose: exp2 via a
 * 12-term Taylor polynomial of 2^f on [0,1) (relative error < 1e-10) and
 * scaling by 2^k through IEEE exponent bits. That keeps render output
 * bit-identical across platforms for the same call sequence.
 */
#include "d2r/mixer.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* Streaming ring capacity per voice, in source frames. */
#define SRING_FRAMES 4096u

const char *d2r_mixer_errstr(int err)
{
    switch (err) {
    case D2R_MIXER_OK:        return "ok";
    case D2R_MIXER_ERR_ARG:   return "bad argument";
    case D2R_MIXER_ERR_LIMIT: return "voice pool exhausted";
    case D2R_MIXER_ERR_NOMEM: return "out of memory";
    case D2R_MIXER_ERR_HANDLE: return "bad voice handle";
    default:                  return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * libm-free dB -> linear
 * ------------------------------------------------------------------ */

/* ln2^k / k! for exp2(f) = sum_k (f ln2)^k / k!, f in [0, 1).
 * Truncating after k=11 leaves a relative error < 1e-10. */
static const double d2r_mix_exp2_coef[12] = {
    1.0,
    0.6931471805599453,
    0.2402265069591007,
    0.055504108664821576,
    0.009618129107628477,
    0.0013333558146428441,
    0.00015403530393381606,
    1.5252733804059838e-05,
    1.3215486790144305e-06,
    1.0178086009239696e-07,
    7.054911620801121e-09,
    4.44553827187081e-10,
};

float d2r_mix_db_to_linear(int32_t cdb)
{
    double x, f, p, scale;
    int32_t k, i;
    uint64_t bits;

    if (cdb >= 0)
        return 1.0f;
    if (cdb <= D2R_MIXER_VOLUME_MIN)
        return 0.0f;

    /* x = cdb/2000 * log2(10), in (-16.61, 0). */
    x = (double)cdb * (3.32192809488736234787 / 2000.0);
    k = (int32_t)x;                      /* truncation toward zero */
    f = x - (double)k;                   /* f in (-1, 0] */
    if (f < 0.0) {
        f += 1.0;
        k -= 1;
    }                                    /* now k = floor(x), f in [0, 1) */

    p = 0.0;
    for (i = 11; i >= 0; i--)
        p = p * f + d2r_mix_exp2_coef[i];

    /* multiply by 2^k by constructing the power of two directly */
    bits = (uint64_t)(k + 1023) << 52;
    memcpy(&scale, &bits, sizeof(scale));
    return (float)(p * scale);
}

/* ------------------------------------------------------------------ *
 * Voice pool
 * ------------------------------------------------------------------ */

enum { VSTATE_FREE = 0, VSTATE_ACTIVE = 1 };

typedef struct {
    /* control domain — guard: mixer->lock */
    uint32_t gen;               /* handle generation (16-bit wrap)        */
    uint8_t state;              /* VSTATE_*                               */
    uint8_t stop_req;
    int32_t volume;             /* hundredths of dB, clamped              */
    int32_t pan;                /* clamped                                */
    uint32_t frequency;         /* playback Hz, clamped                   */

    /* published once at play time under the lock, read-only after */
    uint8_t is_stream;
    const int16_t *buf;         /* sample voice: interleaved s16          */
    uint64_t buf_frames;
    uint16_t ch;                /* source channels, 1 or 2                */
    uint32_t src_rate;          /* source sample rate                     */
    d2r_mixer_stream stream;    /* stream voice                           */

    /* render domain — render thread only (sring pointer handed over) */
    int16_t *sring;             /* streaming ring, NULL for sample voices */
    uint32_t sring_head, sring_len;
    uint8_t eof;
    uint64_t pos;               /* 32.32 source-frame position            */
    uint64_t step;              /* 32.32 source frames per output frame   */
    uint32_t loops_left;        /* repeats remaining                      */
    uint8_t active;             /* snapshot: mix this pass                */
    uint8_t finished;           /* snapshot: retire at end of pass        */
    float gain_l, gain_r;       /* per-pass snapshot incl. pan and volume */
} d2r_voice;

struct d2r_mixer {
    atomic_flag lock;
    uint32_t max_voices;
    int32_t master;             /* hundredths of dB, clamped              */
    d2r_voice *v;
};

static void mix_lock(d2r_mixer *m)
{
    while (atomic_flag_test_and_set_explicit(&m->lock, memory_order_acquire)) {
        /* spin */
    }
}

static void mix_unlock(d2r_mixer *m)
{
    atomic_flag_clear_explicit(&m->lock, memory_order_release);
}

static int32_t clamp_vol(int32_t cdb)
{
    if (cdb > 0)
        return 0;
    if (cdb < D2R_MIXER_VOLUME_MIN)
        return D2R_MIXER_VOLUME_MIN;
    return cdb;
}

static int32_t clamp_pan(int32_t pan)
{
    if (pan > D2R_MIXER_PAN_MAX)
        return D2R_MIXER_PAN_MAX;
    if (pan < D2R_MIXER_PAN_MIN)
        return D2R_MIXER_PAN_MIN;
    return pan;
}

static uint32_t clamp_freq(uint32_t hz)
{
    if (hz > D2R_MIXER_FREQ_MAX)
        return D2R_MIXER_FREQ_MAX;
    if (hz < D2R_MIXER_FREQ_MIN)
        return D2R_MIXER_FREQ_MIN;
    return hz;
}

d2r_mixer *d2r_mixer_create(uint32_t max_voices)
{
    d2r_mixer *m;

    if (max_voices == 0 || max_voices > 0xFFFFu)
        return NULL;
    m = calloc(1, sizeof(*m));
    if (m == NULL)
        return NULL;
    m->v = calloc(max_voices, sizeof(d2r_voice));
    if (m->v == NULL) {
        free(m);
        return NULL;
    }
    atomic_flag_clear(&m->lock);
    m->max_voices = max_voices;
    m->master = 0;
    return m;
}

void d2r_mixer_destroy(d2r_mixer *m)
{
    uint32_t i;

    if (m == NULL)
        return;
    /* Requires exclusive ownership: no concurrent control or render. */
    for (i = 0; i < m->max_voices; i++)
        free(m->v[i].sring);
    free(m->v);
    free(m);
}

uint32_t d2r_mixer_max_voices(const d2r_mixer *m)
{
    return m != NULL ? m->max_voices : 0;
}

/* ------------------------------------------------------------------ *
 * Playback
 * ------------------------------------------------------------------ */

static int validate_opts(const d2r_mixer_voice_opts *o)
{
    if (o == NULL)
        return D2R_MIXER_ERR_ARG;
    if (o->sample.samples != NULL) {
        if (o->sample.frame_count == 0 ||
            (o->sample.channels != 1 && o->sample.channels != 2) ||
            o->sample.sample_rate == 0)
            return D2R_MIXER_ERR_ARG;
    } else if (o->stream.read != NULL) {
        if ((o->stream.channels != 1 && o->stream.channels != 2) ||
            o->stream.sample_rate == 0)
            return D2R_MIXER_ERR_ARG;
    } else {
        return D2R_MIXER_ERR_ARG;
    }
    return D2R_MIXER_OK;
}

int d2r_mixer_play(d2r_mixer *m, const d2r_mixer_voice_opts *o,
                   d2r_mixer_voice *out)
{
    int rc = validate_opts(o);
    d2r_voice *v = NULL;
    uint32_t slot;
    uint32_t gen;
    uint16_t ch;
    uint32_t rate;
    int16_t *sring = NULL;

    if (out != NULL)
        *out = 0;
    if (m == NULL || rc != D2R_MIXER_OK)
        return rc == D2R_MIXER_OK ? D2R_MIXER_ERR_ARG : rc;

    ch = o->sample.samples != NULL ? o->sample.channels : o->stream.channels;
    rate = o->sample.samples != NULL ? o->sample.sample_rate
                                     : o->stream.sample_rate;

    if (o->stream.read != NULL && o->sample.samples == NULL) {
        sring = malloc((size_t)SRING_FRAMES * ch * sizeof(int16_t));
        if (sring == NULL)
            return D2R_MIXER_ERR_NOMEM;
    }

    mix_lock(m);
    for (slot = 0; slot < m->max_voices; slot++) {
        if (m->v[slot].state == VSTATE_FREE) {
            v = &m->v[slot];
            break;
        }
    }
    if (v == NULL) {
        mix_unlock(m);
        free(sring);
        return D2R_MIXER_ERR_LIMIT;
    }
    gen = v->gen + 1;                    /* 0 never issued */
    memset(v, 0, sizeof(*v));
    v->gen = gen;
    v->state = VSTATE_ACTIVE;
    v->volume = clamp_vol(o->volume_cdb);
    v->pan = clamp_pan(o->pan);
    v->frequency = o->frequency != 0 ? clamp_freq(o->frequency) : rate;
    v->is_stream = o->stream.read != NULL && o->sample.samples == NULL;
    v->buf = o->sample.samples;
    v->buf_frames = o->sample.frame_count;
    v->ch = ch;
    v->src_rate = rate;
    if (v->is_stream) {
        v->stream = o->stream;
        v->sring = sring;                /* ownership moves to render side */
    }
    v->pos = 0;
    v->step = ((uint64_t)v->frequency << 32) / D2R_MIXER_RATE;
    v->loops_left = o->loop_count;
    mix_unlock(m);

    if (out != NULL)
        *out = (gen << 16) | (slot + 1u);
    return D2R_MIXER_OK;
}

/* Validate a handle against the pool; must hold the lock. */
static d2r_voice *handle_voice(d2r_mixer *m, d2r_mixer_voice h)
{
    uint32_t slot = (h & 0xFFFFu) - 1u;
    uint32_t gen = h >> 16;

    if (h == 0 || slot >= m->max_voices)
        return NULL;
    if (m->v[slot].state != VSTATE_ACTIVE || m->v[slot].gen != gen)
        return NULL;
    return &m->v[slot];
}

int d2r_mixer_voice_stop(d2r_mixer *m, d2r_mixer_voice h)
{
    d2r_voice *v;

    if (m == NULL)
        return D2R_MIXER_ERR_ARG;
    mix_lock(m);
    v = handle_voice(m, h);
    if (v != NULL)
        v->stop_req = 1;                 /* render pass performs the free */
    mix_unlock(m);
    return v != NULL ? D2R_MIXER_OK : D2R_MIXER_ERR_HANDLE;
}

void d2r_mixer_stop_all(d2r_mixer *m)
{
    uint32_t i;

    if (m == NULL)
        return;
    mix_lock(m);
    for (i = 0; i < m->max_voices; i++)
        if (m->v[i].state == VSTATE_ACTIVE)
            m->v[i].stop_req = 1;
    mix_unlock(m);
}

int d2r_mixer_voice_set_volume(d2r_mixer *m, d2r_mixer_voice h, int32_t cdb)
{
    d2r_voice *v;

    if (m == NULL)
        return D2R_MIXER_ERR_ARG;
    mix_lock(m);
    v = handle_voice(m, h);
    if (v != NULL)
        v->volume = clamp_vol(cdb);
    mix_unlock(m);
    return v != NULL ? D2R_MIXER_OK : D2R_MIXER_ERR_HANDLE;
}

int d2r_mixer_voice_set_pan(d2r_mixer *m, d2r_mixer_voice h, int32_t pan)
{
    d2r_voice *v;

    if (m == NULL)
        return D2R_MIXER_ERR_ARG;
    mix_lock(m);
    v = handle_voice(m, h);
    if (v != NULL)
        v->pan = clamp_pan(pan);
    mix_unlock(m);
    return v != NULL ? D2R_MIXER_OK : D2R_MIXER_ERR_HANDLE;
}

int d2r_mixer_voice_set_frequency(d2r_mixer *m, d2r_mixer_voice h, uint32_t hz)
{
    d2r_voice *v;

    if (m == NULL)
        return D2R_MIXER_ERR_ARG;
    mix_lock(m);
    v = handle_voice(m, h);
    if (v != NULL) {
        v->frequency = clamp_freq(hz);
        /* step is render-domain: the next render snapshot recomputes it */
    }
    mix_unlock(m);
    return v != NULL ? D2R_MIXER_OK : D2R_MIXER_ERR_HANDLE;
}

int d2r_mixer_set_master(d2r_mixer *m, int32_t cdb)
{
    if (m == NULL)
        return D2R_MIXER_ERR_ARG;
    mix_lock(m);
    m->master = clamp_vol(cdb);
    mix_unlock(m);
    return D2R_MIXER_OK;
}

int32_t d2r_mixer_master(const d2r_mixer *m)
{
    int32_t cdb;

    if (m == NULL)
        return 0;
    mix_lock((d2r_mixer *)m);
    cdb = m->master;
    mix_unlock((d2r_mixer *)m);
    return cdb;
}

uint32_t d2r_mixer_active_voices(d2r_mixer *m)
{
    uint32_t i, n = 0;

    if (m == NULL)
        return 0;
    mix_lock(m);
    for (i = 0; i < m->max_voices; i++)
        if (m->v[i].state == VSTATE_ACTIVE)
            n++;
    mix_unlock(m);
    return n;
}

/* ------------------------------------------------------------------ *
 * Render
 * ------------------------------------------------------------------ */

/* Pull more source frames into the streaming ring. Render thread only. */
static void stream_fill(d2r_voice *v)
{
    while (!v->eof && v->sring_len < SRING_FRAMES) {
        uint32_t tail = (v->sring_head + v->sring_len) % SRING_FRAMES;
        uint32_t space = SRING_FRAMES - v->sring_len;
        uint32_t contig = SRING_FRAMES - tail;
        uint32_t want = space < contig ? space : contig;
        uint32_t got;

        if (want == 0)
            break;
        got = v->stream.read(v->stream.user, v->sring + (size_t)tail * v->ch,
                             want);
        if (got == 0) {
            v->eof = 1;
            break;
        }
        if (got > want)                   /* misbehaving callback: clamp */
            got = want;
        v->sring_len += got;
    }
}

/* Ring frame i relative to the current head (must be < sring_len). */
static int16_t ring_at(const d2r_voice *v, uint32_t i, uint16_t c)
{
    uint32_t idx = (v->sring_head + i) % SRING_FRAMES;
    return v->sring[(size_t)idx * v->ch + c];
}

/* ADD one output frame of a voice at fixed-point position `pos` to *l and
 * *r (voices sum; render zeroes the buffer first). Returns 1 to continue,
 * 2 after rendering the final frame of a stream (exhausted), 0 when the
 * voice must finish without rendering this position. */
static int voice_frame(d2r_voice *v, uint64_t pos, float *l, float *r)
{
    float fl, fr;
    uint64_t i = pos >> 32;
    uint64_t i1;
    float frac = (float)(double)(pos & 0xFFFFFFFFull) * (1.0f / 4294967296.0f);
    int finish_after = 0;
    /* Zero-init is dead in every read path (ch is 1 or 2, so the loop
     * below writes each element before any read); it only stops GCC -O1
     * from warning maybe-uninitialized when it cannot prove ch >= 1
     * through the voice pool. */
    float s[2] = { 0.0f, 0.0f }, t[2] = { 0.0f, 0.0f };
    uint16_t c;

    if (v->is_stream) {
        if (!v->eof && v->sring_len < i + 2)
            stream_fill(v);
        if (v->sring_len <= i)
            return 0;                     /* stream exhausted */
        if (v->eof && v->sring_len <= i + 1)
            finish_after = 1;             /* last frame: no next sample */
        i1 = (v->sring_len > i + 1) ? i + 1 : i;
    } else {
        if (i >= v->buf_frames)
            return 0;
        if (i + 1 >= v->buf_frames) {
            /* Last source frame: interpolation continues at frame 0 when
             * the voice loops (voice_advance performs the actual wrap);
             * otherwise clamp to the final sample. */
            i1 = (v->loops_left != 0) ? 0 : v->buf_frames - 1;
        } else {
            i1 = i + 1;
        }
    }

    for (c = 0; c < v->ch; c++) {
        float s0, s1;
        if (v->is_stream) {
            s0 = (float)ring_at(v, (uint32_t)i, c);
            s1 = (float)ring_at(v, (uint32_t)i1, c);
        } else {
            s0 = (float)v->buf[i * v->ch + c];
            s1 = (float)v->buf[i1 * v->ch + c];
        }
        s[c] = s0 * (1.0f / 32768.0f);   /* normalized float output */
        t[c] = s1 * (1.0f / 32768.0f);
    }
    fl = s[0] + (t[0] - s[0]) * frac;
    if (v->ch == 2)
        fr = s[1] + (t[1] - s[1]) * frac;
    else
        fr = fl;                             /* mono: same value, own gain */
    *l += fl * v->gain_l;
    *r += fr * v->gain_r;
    return finish_after ? 2 : 1;
}

/* Advance the position, wrapping loops and consuming stream-ring frames;
 * returns 0 when the voice must finish (past the end, loops exhausted). */
static int voice_advance(d2r_voice *v)
{
    uint64_t end;

    if (v->is_stream) {
        /* Consume the whole source frames we stepped over. A step above 1
         * (frequency > device rate) can skip past the buffered frames:
         * refill and keep skipping, finishing when the stream is dry. */
        uint64_t i = v->pos >> 32;
        v->pos -= i << 32;               /* keep the fractional part */
        while (i > 0) {
            uint32_t take;
            if (v->sring_len == 0) {
                if (!v->eof)
                    stream_fill(v);
                if (v->sring_len == 0)
                    return 0;
            }
            take = i < v->sring_len ? (uint32_t)i : v->sring_len;
            v->sring_head = (v->sring_head + take) % SRING_FRAMES;
            v->sring_len -= take;
            i -= take;
        }
        return 1;
    }

    end = v->buf_frames << 32;
    while (v->pos >= end) {
        if (v->loops_left == D2R_MIXER_LOOP_FOREVER) {
            v->pos -= end;
        } else if (v->loops_left > 0) {
            v->loops_left--;
            v->pos -= end;
        } else {
            v->pos = 0;
            return 0;
        }
    }
    return 1;
}

void d2r_mixer_render(d2r_mixer *m, float *out, uint32_t frames)
{
    float master_gain;
    uint32_t n, i;

    if (m == NULL || out == NULL || frames == 0)
        return;

    mix_lock(m);
    master_gain = d2r_mix_db_to_linear(m->master);
    for (i = 0; i < m->max_voices; i++) {
        d2r_voice *v = &m->v[i];
        v->finished = 0;
        v->active = 0;
        if (v->state != VSTATE_ACTIVE)
            continue;
        if (v->stop_req) {
            v->finished = 1;
            continue;
        }
        /* snapshot control state into render state */
        v->active = 1;
        {
            float vol = d2r_mix_db_to_linear(v->volume);
            if (v->pan >= 0) {
                v->gain_l = vol * d2r_mix_db_to_linear(-v->pan);
                v->gain_r = vol;
            } else {
                v->gain_l = vol;
                v->gain_r = vol * d2r_mix_db_to_linear(v->pan);
            }
            v->gain_l *= master_gain;
            v->gain_r *= master_gain;
        }
        /* step = frequency / device rate (SetFrequency replaces the
         * buffer rate; snapshot so mid-pass changes land next pass) */
        v->step = ((uint64_t)v->frequency << 32) / D2R_MIXER_RATE;
    }
    mix_unlock(m);

    memset(out, 0, (size_t)frames * D2R_MIXER_CHANNELS * sizeof(float));

    for (i = 0; i < m->max_voices; i++) {
        d2r_voice *v = &m->v[i];
        if (!v->active)
            continue;

        for (n = 0; n < frames; n++) {
            int rc = voice_frame(v, v->pos, &out[2 * n], &out[2 * n + 1]);
            if (rc == 0) {
                v->finished = 1;
                break;
            }
            if (rc == 2) {
                v->finished = 1;
                break;
            }
            v->pos += v->step;
            if (!voice_advance(v)) {
                v->finished = 1;
                break;
            }
        }
    }

    /* Retire finished voices. The stream-ring free happens under the lock:
     * the render thread owns that memory, and retiring here is the only
     * safe point (the game thread must never free mixed memory). free()
     * under a spinlock is bounded and rare (voice end). */
    mix_lock(m);
    for (i = 0; i < m->max_voices; i++) {
        d2r_voice *v = &m->v[i];
        if (v->state == VSTATE_ACTIVE && v->finished) {
            v->state = VSTATE_FREE;
            v->gen++;                    /* invalidate the old handle */
            v->stop_req = 0;
            free(v->sring);              /* NULL for sample voices */
            v->sring = NULL;
        }
    }
    mix_unlock(m);
}

void d2r_mixer_render_s16(d2r_mixer *m, int16_t *out, uint32_t frames)
{
    float buf[1024 * D2R_MIXER_CHANNELS];
    uint32_t done = 0;

    if (m == NULL || out == NULL)
        return;
    while (done < frames) {
        uint32_t chunk = frames - done;
        uint32_t n, k;
        if (chunk > 1024)
            chunk = 1024;
        d2r_mixer_render(m, buf, chunk);
        for (n = 0; n < chunk; n++) {
            for (k = 0; k < D2R_MIXER_CHANNELS; k++) {
                float x = buf[2 * n + k] * 32768.0f;   /* normalized -> s16 */
                int r;
                if (x >= 32767.0f)
                    r = 32767;
                else if (x <= -32768.0f)
                    r = -32768;
                else
                    r = (int)(x + (x >= 0.0f ? 0.5f : -0.5f));
                out[(size_t)(done + n) * D2R_MIXER_CHANNELS + k] = (int16_t)r;
            }
        }
        done += chunk;
    }
}
