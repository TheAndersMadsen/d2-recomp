/* sdl_audio.c — SDL3 output backend for the d2r mixer. See sdl_audio.h.
 *
 * One SDL audio stream per open call, bound to the default playback
 * device. Our side of the stream is fixed: float32, stereo,
 * D2R_MIXER_RATE; SDL converts to whatever the device really runs. The
 * stream callback asks for `additional_amount` bytes. We render exactly
 * that many frames in fixed-size blocks and push them.
 *
 * The render context (fn + user) lives in a heap block. Its pointer is
 * kept in the stream's property group so close can free it after
 * SDL_DestroyAudioStream has joined the callback.
 */
#include "sdl_audio.h"

#include <stdlib.h>

#define D2R_SDL_AUDIO_BLOCK 512u /* frames per render call */
#define D2R_SDL_AUDIO_PROP  "d2r.sdl_audio.ctx"

typedef struct sdl_audio_ctx {
    d2r_sdl_audio_render_fn fn;
    void *user;
    float block[D2R_SDL_AUDIO_BLOCK * D2R_MIXER_CHANNELS];
} sdl_audio_ctx;

static void SDLCALL sdl_audio_cb(void *userdata, SDL_AudioStream *stream,
                                 int additional_amount, int total_amount)
{
    sdl_audio_ctx *ctx = userdata;
    const int frame_bytes = (int)(sizeof(float) * D2R_MIXER_CHANNELS);
    int frames = additional_amount / frame_bytes;

    (void)total_amount;
    if (additional_amount % frame_bytes)
        frames++;
    while (frames > 0) {
        uint32_t n = frames > (int)D2R_SDL_AUDIO_BLOCK ? D2R_SDL_AUDIO_BLOCK
                                                       : (uint32_t)frames;
        ctx->fn(ctx->user, ctx->block, n);
        if (!SDL_PutAudioStreamData(stream, ctx->block, (int)n * frame_bytes))
            return;
        frames -= (int)n;
    }
}

static void mixer_render_fn(void *user, float *out, uint32_t frames)
{
    d2r_mixer_render((d2r_mixer *)user, out, frames);
}

int d2r_sdl_audio_init(void)
{
    if (SDL_WasInit(SDL_INIT_AUDIO))
        return 0;
    return SDL_InitSubSystem(SDL_INIT_AUDIO) ? 0 : -1;
}

SDL_AudioStream *d2r_sdl_audio_open_renderer(d2r_sdl_audio_render_fn fn,
                                             void *user)
{
    SDL_AudioSpec spec;
    SDL_AudioStream *stream;
    sdl_audio_ctx *ctx;

    if (!fn) {
        SDL_SetError("d2r_sdl_audio_open_renderer: NULL render function");
        return NULL;
    }
    ctx = calloc(1, sizeof(*ctx));
    if (!ctx) {
        SDL_OutOfMemory();
        return NULL;
    }
    ctx->fn = fn;
    ctx->user = user;

    spec.format = SDL_AUDIO_F32;
    spec.channels = (int)D2R_MIXER_CHANNELS;
    spec.freq = (int)D2R_MIXER_RATE;
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                       &spec, sdl_audio_cb, ctx);
    if (!stream) {
        free(ctx);
        return NULL;
    }
    if (!SDL_SetPointerProperty(SDL_GetAudioStreamProperties(stream),
                                D2R_SDL_AUDIO_PROP, ctx)) {
        SDL_DestroyAudioStream(stream);
        free(ctx);
        return NULL;
    }
    return stream; /* devices opened this way start paused */
}

SDL_AudioStream *d2r_sdl_audio_open(d2r_mixer *mixer)
{
    if (!mixer) {
        SDL_SetError("d2r_sdl_audio_open: NULL mixer");
        return NULL;
    }
    return d2r_sdl_audio_open_renderer(mixer_render_fn, mixer);
}

int d2r_sdl_audio_start(SDL_AudioStream *stream)
{
    if (!stream)
        return -1;
    return SDL_ResumeAudioStreamDevice(stream) ? 0 : -1;
}

void d2r_sdl_audio_set_paused(SDL_AudioStream *stream, int paused)
{
    if (!stream)
        return;
    if (paused)
        SDL_PauseAudioStreamDevice(stream);
    else
        SDL_ResumeAudioStreamDevice(stream);
}

void d2r_sdl_audio_close(SDL_AudioStream *stream)
{
    sdl_audio_ctx *ctx;

    if (!stream)
        return;
    ctx = SDL_GetPointerProperty(SDL_GetAudioStreamProperties(stream),
                                 D2R_SDL_AUDIO_PROP, NULL);
    SDL_DestroyAudioStream(stream); /* waits for an in-flight callback */
    free(ctx);
}

void d2r_sdl_audio_quit(void)
{
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

/* ==================================================================== *
 * build/d2r_sound — headless/live smoke CLI for the native audio stack.
 * See docs/platform/AUDIO.md. MPQ -> wavfile -> mixer -> SDL3 (or a
 * WAV dump with no audio device at all).
 * ==================================================================== */
#ifdef D2R_SOUND_CLI

#include <stdio.h>
#include <string.h>
#include "d2r/mpq.h"
#include "d2r/wavfile.h"

static const char *const sound_archives[] = {
    "d2sfx.mpq", "d2music.mpq", "d2xmusic.mpq", "d2speech.mpq",
    "d2data.mpq", "d2exp.mpq", "patch_d2.mpq", "d2char.mpq",
    "d2xtalk.mpq", NULL
};

static void sound_usage(void)
{
    printf(
        "usage: d2r_sound (--mpq-dir DIR --wav NAME | --file PATH.wav)\n"
        "                 [options]\n"
        "options:\n"
        "  --info            print source format only (default)\n"
        "  --dump OUT.wav    headless render: mix --seconds and write WAV\n"
        "                    (no audio device is opened)\n"
        "  --device          play live through the SDL3 default device\n"
        "  --seconds N       duration (default 5.0, fractional ok)\n"
        "  --volume CDB      DirectSound hundredths-of-dB attenuation\n"
        "                    (0 = unity, -10000 = silence)\n"
        "  --pan N           -10000 (left) .. 10000 (right)\n"
        "  --freq HZ         SetFrequency-style playback rate\n"
        "                    (0 = source rate)\n"
        "  --master CDB      mixer master volume\n"
        "  --loop            loop the voice forever\n");
}

static uint8_t *read_file_bytes(const char *path, uint64_t *size_out)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long len;

    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = malloc((size_t)len);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *size_out = (uint64_t)len;
    return buf;
}

/* Try every known archive under mpq_dir until one yields `name`. */
static uint8_t *read_mpq_bytes(const char *mpq_dir, const char *name,
                               uint64_t *size_out, char found_in[64])
{
    uint8_t *data = NULL;
    int i;

    for (i = 0; sound_archives[i] != NULL && data == NULL; i++) {
        char path[1024];
        d2r_mpq_archive *a = NULL;
        uint8_t *d = NULL;
        uint64_t sz = 0;

        if (snprintf(path, sizeof(path), "%s/%s", mpq_dir,
                     sound_archives[i]) >= (int)sizeof(path))
            continue;
        if (d2r_mpq_open(&a, path) != D2R_MPQ_OK)
            continue;
        if (d2r_mpq_read_file(a, name, &d, &sz) == D2R_MPQ_OK) {
            data = d;
            *size_out = sz;
            snprintf(found_in, 64, "%s", sound_archives[i]);
        }
        d2r_mpq_close(a);
    }
    return data;
}

static int write_wav_s16(const char *path, const int16_t *samples,
                         uint32_t frames)
{
    FILE *f = fopen(path, "wb");
    const uint32_t data_bytes = frames * 4u;
    uint8_t hdr[44];

    if (f == NULL)
        return -1;
    memcpy(hdr + 0, "RIFF", 4);
    hdr[4] = (uint8_t)(36 + data_bytes);
    hdr[5] = (uint8_t)((36 + data_bytes) >> 8);
    hdr[6] = (uint8_t)((36 + data_bytes) >> 16);
    hdr[7] = (uint8_t)((36 + data_bytes) >> 24);
    memcpy(hdr + 8, "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);
    hdr[16] = 16; hdr[17] = 0; hdr[18] = 0; hdr[19] = 0;
    hdr[20] = 1; hdr[21] = 0;                    /* PCM */
    hdr[22] = 2; hdr[23] = 0;                    /* stereo */
    hdr[24] = (uint8_t)D2R_MIXER_RATE;           /* 48000 */
    hdr[25] = (uint8_t)(D2R_MIXER_RATE >> 8);
    hdr[26] = 0; hdr[27] = 0;
    hdr[28] = 0; hdr[29] = 0xE2; hdr[30] = 0x04; hdr[31] = 0; /* 48000*4 */
    hdr[32] = 4; hdr[33] = 0;                    /* block align */
    hdr[34] = 16; hdr[35] = 0;                   /* bits */
    memcpy(hdr + 36, "data", 4);
    hdr[40] = (uint8_t)data_bytes;
    hdr[41] = (uint8_t)(data_bytes >> 8);
    hdr[42] = (uint8_t)(data_bytes >> 16);
    hdr[43] = (uint8_t)(data_bytes >> 24);
    if (fwrite(hdr, 1, 44, f) != 44 ||
        fwrite(samples, 2, (size_t)frames * 2, f) != (size_t)frames * 2) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

int d2r_sound_main(int argc, char **argv)
{
    const char *mpq_dir = "priv/game/1.14d";
    const char *mpq_name = NULL;
    const char *file_path = NULL;
    const char *dump_path = NULL;
    int live = 0, do_loop = 0, info_only = 1;
    double seconds = 5.0;
    int32_t volume_cdb = 0, pan = 0, master_cdb = 0;
    uint32_t freq = 0;
    uint64_t raw_size = 0;
    uint8_t *raw = NULL;
    char found_in[64] = "(file)";
    d2r_wav *wav = NULL;
    d2r_mixer *mixer = NULL;
    d2r_mixer_voice_opts opts;
    d2r_mixer_voice voice = 0;
    int rc = 1;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--mpq-dir") == 0 && i + 1 < argc) {
            mpq_dir = argv[++i];
        } else if (strcmp(argv[i], "--wav") == 0 && i + 1 < argc) {
            mpq_name = argv[++i];
        } else if (strcmp(argv[i], "--file") == 0 && i + 1 < argc) {
            file_path = argv[++i];
        } else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) {
            dump_path = argv[++i];
            info_only = 0;
        } else if (strcmp(argv[i], "--device") == 0) {
            live = 1;
            info_only = 0;
        } else if (strcmp(argv[i], "--info") == 0) {
            info_only = 1;
        } else if (strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) {
            seconds = atof(argv[++i]);
        } else if (strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
            volume_cdb = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--pan") == 0 && i + 1 < argc) {
            pan = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--freq") == 0 && i + 1 < argc) {
            freq = (uint32_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--master") == 0 && i + 1 < argc) {
            master_cdb = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--loop") == 0) {
            do_loop = 1;
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            sound_usage();
            return 0;
        } else {
            fprintf(stderr, "d2r_sound: unknown/missing arg '%s'\n", argv[i]);
            sound_usage();
            return 1;
        }
    }
    if (mpq_name == NULL && file_path == NULL) {
        sound_usage();
        return 1;
    }

    if (file_path != NULL) {
        raw = read_file_bytes(file_path, &raw_size);
        if (raw == NULL) {
            fprintf(stderr, "d2r_sound: cannot read %s\n", file_path);
            return 1;
        }
    } else {
        raw = read_mpq_bytes(mpq_dir, mpq_name, &raw_size, found_in);
        if (raw == NULL) {
            fprintf(stderr, "d2r_sound: '%s' not found in any archive "
                            "under %s\n", mpq_name, mpq_dir);
            return 1;
        }
    }

    {
        int pr = d2r_wav_parse(raw, (size_t)raw_size, &wav);
        if (pr != D2R_WAV_OK) {
            fprintf(stderr, "d2r_sound: %s: %s\n", mpq_name ? mpq_name
                                    : file_path, d2r_wav_errstr(pr));
            goto out;
        }
    }
    printf("source : %s (%s, %llu bytes)\n", mpq_name ? mpq_name : file_path,
           found_in, (unsigned long long)raw_size);
    printf("format : %u Hz, %u ch, tag %u, %u bits, %u frames (%.3f s)\n",
           wav->sample_rate, wav->channels, wav->src_tag, wav->src_bits,
           wav->frame_count,
           (double)wav->frame_count / (double)wav->sample_rate);

    if (info_only || (dump_path == NULL && !live)) {
        rc = 0;
        goto out;
    }

    mixer = d2r_mixer_create(8);
    if (mixer == NULL) {
        fprintf(stderr, "d2r_sound: mixer create failed\n");
        goto out;
    }
    d2r_mixer_set_master(mixer, master_cdb);
    memset(&opts, 0, sizeof(opts));
    opts.sample.samples = wav->samples;
    opts.sample.frame_count = wav->frame_count;
    opts.sample.channels = wav->channels;
    opts.sample.sample_rate = wav->sample_rate;
    opts.volume_cdb = volume_cdb;
    opts.pan = pan;
    opts.frequency = freq;
    opts.loop_count = do_loop ? D2R_MIXER_LOOP_FOREVER : 0;
    if (d2r_mixer_play(mixer, &opts, &voice) != D2R_MIXER_OK) {
        fprintf(stderr, "d2r_sound: play failed\n");
        goto out;
    }
    printf("voice  : handle %u, volume %d cdb, pan %d, freq %u, loop %s\n",
           voice, volume_cdb, pan, freq, do_loop ? "forever" : "off");

    if (dump_path != NULL) {
        /* headless: render deterministically, write a 48 kHz stereo WAV */
        const uint32_t total_frames = (uint32_t)(seconds * 48000.0);
        int16_t *pcm = malloc((size_t)total_frames * 4);
        uint32_t done = 0;
        long peak = 0;
        double energy = 0.0;

        if (pcm == NULL) {
            fprintf(stderr, "d2r_sound: out of memory\n");
            goto out;
        }
        while (done < total_frames) {
            uint32_t chunk = total_frames - done;
            uint32_t k;
            if (chunk > 480)
                chunk = 480;
            d2r_mixer_render_s16(mixer, pcm + (size_t)done * 2, chunk);
            for (k = 0; k < chunk * 2; k++) {
                long v = pcm[(size_t)done * 2 + k];
                if (v < 0)
                    v = -v;
                if (v > peak)
                    peak = v;
                energy += (double)v * (double)v;
            }
            done += chunk;
        }
        if (write_wav_s16(dump_path, pcm, total_frames) != 0) {
            fprintf(stderr, "d2r_sound: cannot write %s\n", dump_path);
            free(pcm);
            goto out;
        }
        printf("dump   : %s: %u frames (%.3f s) of 48 kHz stereo s16\n",
               dump_path, total_frames, (double)total_frames / 48000.0);
        printf("mix    : peak %ld / 32767, mean-square %.1f, active voices "
               "left %u\n", peak,
               energy / (double)(total_frames * 2),
               d2r_mixer_active_voices(mixer));
        free(pcm);
        rc = 0;
    } else if (live) {
        SDL_AudioStream *stream;

        if (d2r_sdl_audio_init() != 0) {
            fprintf(stderr, "d2r_sound: SDL audio init: %s\n", SDL_GetError());
            goto out;
        }
        stream = d2r_sdl_audio_open(mixer);
        if (stream == NULL) {
            fprintf(stderr, "d2r_sound: open stream: %s\n", SDL_GetError());
            goto out;
        }
        if (d2r_sdl_audio_start(stream) != 0) {
            fprintf(stderr, "d2r_sound: start: %s\n", SDL_GetError());
            d2r_sdl_audio_close(stream);
            goto out;
        }
        printf("device : playing %.1f s on the default playback device\n",
               seconds);
        SDL_Delay((Uint32)(seconds * 1000.0));
        d2r_sdl_audio_close(stream);
        d2r_sdl_audio_quit();
        printf("device : done\n");
        rc = 0;
    }

out:
    d2r_mixer_destroy(mixer);
    d2r_wav_free(wav);
    free(raw);
    return rc;
}

int main(int argc, char **argv)
{
    return d2r_sound_main(argc, argv);
}

#endif /* D2R_SOUND_CLI */
