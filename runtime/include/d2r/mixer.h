/* d2r/mixer.h — portable software audio mixer core (SDL-free, libm-free).
 *
 * This is the native engine the future DirectSound adapter will drive: a
 * fixed-format voice mixer that is deterministic (same state + same calls
 * -> bit-identical float output), so it is unit-tested headless via
 * d2r_mixer_render without any audio hardware. platform/host/sdl_audio.c
 * pulls d2r_mixer_render from an SDL3 audio stream callback.
 *
 * Device format: 48000 Hz, stereo, interleaved float (D2R_MIXER_RATE,
 * D2R_MIXER_CHANNELS). Sources are signed 16-bit interleaved (1 or 2
 * channels) at their own rate — exactly what d2r/wavfile.h produces.
 *
 * DirectSound-shaped controls:
 *   - volume in hundredths of a decibel (DS SetVolume): 0 = unity,
 *     D2R_MIXER_VOLUME_MIN (-10000, i.e. -100 dB) = silence; clamped.
 *     d2r_mix_db_to_linear maps cdb -> linear gain exactly at the endpoints
 *     and to 10^(cdb/2000) elsewhere (relative error < 1e-9).
 *   - pan in DS units -10000..10000: negative attenuates the RIGHT channel,
 *     positive the LEFT, both by |pan|/100 dB; at the extremes the
 *     panned-against channel is exactly 0.
 *   - frequency in Hz (DS SetFrequency semantics): the voice consumes
 *     `frequency` source samples per second of output, i.e. the resample
 *     step is frequency / D2R_MIXER_RATE and the pitch factor relative to
 *     the buffer's native rate is frequency / sample_rate. Default is the
 *     source rate. Resampling is linear interpolation at 32.32 fixed point.
 *
 * Voice lifecycle:
 *   - d2r_mixer_play starts a sample voice (whole buffer in memory) or a
 *     streaming voice (pull callback), returning a handle. loop_count 0 =
 *     play once, UINT32_MAX = loop forever, N = N extra repetitions.
 *   - handles are slot+generation; a finished or stopped voice invalidates
 *     its handle. Voices free themselves at the end of the render pass in
 *     which they finish.
 *   - stop takes effect at the start of the next render pass (API callers
 *     observe it immediately; inside one render pass a voice already
 *     snapshotted keeps playing to the end of that pass).
 *
 * Threading: one C11 atomic_flag spinlock guards the control state (play/
 * stop/param sets, slot allocation, handle validation). Critical sections
 * are tiny (field copies); the render pass mixes outside the lock and
 * streaming read callbacks run outside the lock. The game thread calls the
 * control API freely while an audio thread renders. The streaming
 * callback must not call back into the mixer and must do its own
 * synchronization on its user data.
 *
 * Determinism: d2r_mixer_render output depends only on (voice pool size,
 * sequence of API calls, render sizes). No floating-point environment
 * dependence beyond normal float ops; no libm. Master volume applies after
 * the per-voice mix; render zeroes the output first, then adds voices in
 * slot order.
 */
#ifndef D2R_MIXER_H
#define D2R_MIXER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_MIXER_RATE       48000u
#define D2R_MIXER_CHANNELS   2u

/* DirectSound DSBVOLUME_MIN: hundredths of dB. */
#define D2R_MIXER_VOLUME_MIN (-10000)
/* DirectSound DSBPAN_LEFT / DSBPAN_RIGHT. */
#define D2R_MIXER_PAN_MIN    (-10000)
#define D2R_MIXER_PAN_MAX    10000
/* Frequency clamp (DS allowed 100..100000; we accept a superset). */
#define D2R_MIXER_FREQ_MIN   1u
#define D2R_MIXER_FREQ_MAX   200000u

#define D2R_MIXER_LOOP_FOREVER UINT32_MAX

enum {
    D2R_MIXER_OK = 0,
    D2R_MIXER_ERR_ARG = 1,    /* NULL/out-arg misuse                        */
    D2R_MIXER_ERR_LIMIT,      /* voice pool exhausted                       */
    D2R_MIXER_ERR_NOMEM,
    D2R_MIXER_ERR_HANDLE,     /* unknown/finished voice handle              */
};

const char *d2r_mixer_errstr(int err);

typedef struct d2r_mixer d2r_mixer;
typedef uint32_t d2r_mixer_voice;      /* 0 is never a valid handle      */

/* Whole-buffer sample source (caller owns the memory for the voice's
 * lifetime; a voice keeps the pointer until it finishes or is stopped). */
typedef struct d2r_mixer_sample {
    const int16_t *samples;    /* interleaved s16; NULL -> not a sample voice */
    uint32_t frame_count;
    uint16_t channels;         /* 1 or 2                                     */
    uint32_t sample_rate;      /* >= 1                                       */
} d2r_mixer_sample;

/* Streaming source: the mixer pulls blocks of s16 frames at `sample_rate`
 * on the render thread (outside the mixer lock). Return the number of
 * frames filled; 0 ends the stream (the voice then finishes). */
typedef struct d2r_mixer_stream {
    uint32_t (*read)(void *user, int16_t *dst, uint32_t frames);
    void *user;
    uint16_t channels;         /* 1 or 2                                     */
    uint32_t sample_rate;      /* >= 1                                       */
} d2r_mixer_stream;

typedef struct d2r_mixer_voice_opts {
    d2r_mixer_sample sample;   /* used when sample.samples != NULL           */
    d2r_mixer_stream stream;   /* otherwise stream.read must be non-NULL     */
    int32_t volume_cdb;        /* [D2R_MIXER_VOLUME_MIN, 0]                  */
    int32_t pan;               /* [D2R_MIXER_PAN_MIN, D2R_MIXER_PAN_MAX]     */
    uint32_t frequency;        /* playback Hz; 0 = source sample_rate        */
    uint32_t loop_count;       /* 0 once, N: +N repeats, FOREVER             */
} d2r_mixer_voice_opts;

/* Hundredths-of-dB attenuation (DS SetVolume) -> linear gain.
 * cdb >= 0: exactly 1.0f. cdb <= -10000: exactly 0.0f.
 * Otherwise 10^(cdb/2000), relative error < 1e-9 vs double math. */
float d2r_mix_db_to_linear(int32_t cdb);

/* Lifetime. max_voices >= 1 (practical pools: 16..64). */
d2r_mixer *d2r_mixer_create(uint32_t max_voices);
void d2r_mixer_destroy(d2r_mixer *m);
uint32_t d2r_mixer_max_voices(const d2r_mixer *m);

/* Start a voice. On failure *out (nullable) is set to 0. */
int d2r_mixer_play(d2r_mixer *m, const d2r_mixer_voice_opts *opts,
                   d2r_mixer_voice *out);

/* Control calls; invalid handles return D2R_MIXER_ERR_HANDLE. */
int d2r_mixer_voice_stop(d2r_mixer *m, d2r_mixer_voice v);
int d2r_mixer_voice_set_volume(d2r_mixer *m, d2r_mixer_voice v, int32_t cdb);
int d2r_mixer_voice_set_pan(d2r_mixer *m, d2r_mixer_voice v, int32_t pan);
int d2r_mixer_voice_set_frequency(d2r_mixer *m, d2r_mixer_voice v, uint32_t hz);
int d2r_mixer_set_master(d2r_mixer *m, int32_t cdb);
int32_t d2r_mixer_master(const d2r_mixer *m);
/* Stop and free every voice (e.g. between game screens). */
void d2r_mixer_stop_all(d2r_mixer *m);

/* Deterministic mix into interleaved stereo float, out[frames * 2].
 * May be called from any thread (one caller at a time), or not at all
 * while a device does it. NULL out or zero frames is a no-op. */
void d2r_mixer_render(d2r_mixer *m, float *out, uint32_t frames);
/* Same mix, clamped and rounded to interleaved s16. */
void d2r_mixer_render_s16(d2r_mixer *m, int16_t *out, uint32_t frames);

/* Diagnostics: voices that are active right now (i.e. will be mixed by
 * the next render). */
uint32_t d2r_mixer_active_voices(d2r_mixer *m);

#ifdef __cplusplus
}
#endif
#endif /* D2R_MIXER_H */
