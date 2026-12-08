/* cine_ffmpeg.c — Bink (.bik) / Smacker (.smk) decode via FFmpeg, present
 * through the SDL3 host. See cine.h for the API contract and
 * docs/reversing/CINEMATICS.md for the full story.
 *
 * FFmpeg is linked DYNAMICALLY (pkg-config libavformat/libavcodec/
 * libswscale/libswresample; LGPL — legal notes in
 * docs/reversing/CINEMATICS.md §7).
 *
 * Layout of this file:
 *   1. d2r_cine_memsrc   — the in-memory byte source behind a custom
 *                          AVIOContext (cine.h; unit-tested in cine_test.c)
 *   2. d2r_cine core     — open/info/next/skip/close (SDL-free)
 *   3. fit/blit          — pure letterbox helpers (SDL-free)
 *   4. D2R_CINE_CLI      — the build/d2r_cine player CLI (SDL3 host):
 *                          MPQ stack -> open_memory -> video backend
 *                          present + SDL audio, --frames/--screenshot/
 *                          --audio-dump/--skip, headless via
 *                          SDL_VIDEO_DRIVER=offscreen + --nopace.
 */
#include "cine.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ================================================================== *
 * 1. Memory byte source (avio callbacks)
 * ================================================================== */

struct d2r_cine_memsrc {
    const uint8_t *data;
    int64_t        size;
    int64_t        pos;
};

d2r_cine_memsrc *d2r_cine_memsrc_create(const uint8_t *data, size_t len) {
    if (!data || len == 0 || len > (size_t)INT64_MAX) return NULL;
    d2r_cine_memsrc *s = malloc(sizeof *s);
    if (!s) return NULL;
    s->data = data;
    s->size = (int64_t)len;
    s->pos  = 0;
    return s;
}

void d2r_cine_memsrc_free(d2r_cine_memsrc *s) { free(s); }

int64_t d2r_cine_memsrc_size(d2r_cine_memsrc *s) { return s ? s->size : -1; }

int d2r_cine_memsrc_read(void *opaque, uint8_t *buf, int buf_size) {
    d2r_cine_memsrc *s = opaque;
    if (!s || !buf || buf_size <= 0) return -1;
    int64_t avail = s->size - s->pos;          /* never < 0: pos in [0,size] */
    if (avail <= 0) return 0;                  /* EOF */
    int64_t n = avail < buf_size ? avail : buf_size;
    memcpy(buf, s->data + s->pos, (size_t)n);
    s->pos += n;
    return (int)n;
}

int64_t d2r_cine_memsrc_seek(void *opaque, int64_t offset, int whence) {
    d2r_cine_memsrc *s = opaque;
    if (!s) return -1;

    if (whence & D2R_CINE_AVISEEK_SIZE) return s->size;
    whence &= ~(int64_t)D2R_CINE_AVISEEK_SIZE; /* flag + real whence may or */

    int64_t base;
    switch (whence) {                          /* may not be combined */
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = s->pos; break;
    case SEEK_END: base = s->size; break;
    default: return -1;
    }
    if (offset > INT64_MAX - base) return -1;  /* overflow */
    int64_t pos = base + offset;
    if (pos < 0 || pos > s->size) return -1;   /* [0, size] only */
    s->pos = pos;
    return pos;
}

int d2r_cine_avio_read(void *opaque, uint8_t *buf, int buf_size) {
    int n = d2r_cine_memsrc_read(opaque, buf, buf_size);
    return n == 0 ? AVERROR_EOF : n;       /* 0 means retry to avio */
}

/* ================================================================== *
 * 2. Player core (SDL-free)
 * ================================================================== */

struct d2r_cine {
    /* ffmpeg demux/decode */
    AVFormatContext   *fmt;
    AVIOContext       *avio;
    d2r_cine_memsrc   *src;
    AVCodecContext    *vctx, *actx;
    AVPacket          *pkt;
    AVFrame           *frame;
    struct SwsContext *sws;
    SwrContext        *swr;
    int                vs, as;      /* stream indexes */
    int                eos, vdrained, adrained;
    int64_t            vpts;        /* stashed video packet pts (stream tb) */

    /* outputs, owned here, valid until the next next()/close */
    uint8_t           *rgba;  size_t rgba_cap;
    int16_t           *pcm;   size_t pcm_cap;   /* frames of D2R_CINE_AUDIO_CH */
    int                pcm_n;

    d2r_cine_info      info;
    d2r_cine_bink_metadata bink_metadata;
    int                skip, frames, errs;
    char               err[256];
};

/* Conservative wave-27 profile, not a general Bink validator. All byte
 * offsets are relative to the supplied movie origin. No payload is decoded. */
static uint32_t cine_le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static d2r_cine_bink_metadata cine_bink_metadata(const uint8_t *p, size_t len) {
    d2r_cine_bink_metadata m = {.header_dimension_mode = UINT32_MAX};
    if (!p || len < 44 || memcmp(p, "BIK", 3) ||
        (p[3] != 'f' && p[3] != 'g' && p[3] != 'h' && p[3] != 'i'))
        return m;
    uint64_t extent = (uint64_t)cine_le32(p + 4) + 8;
    uint32_t count = cine_le32(p + 8), largest = cine_le32(p + 12);
    uint32_t indexes = cine_le32(p + 16), w = cine_le32(p + 20);
    uint32_t h = cine_le32(p + 24), tracks = cine_le32(p + 40);
    if (extent > UINT32_MAX || extent > 64u * 1024u * 1024u ||
        extent > len || extent < 44 || !count || count > 1000000 ||
        indexes != count || !w || w > INT32_MAX || !h || h > INT32_MAX ||
        !cine_le32(p + 28) || !cine_le32(p + 32) || tracks > 256 ||
        !largest || largest > extent)
        return m;
    uint64_t start = 44 + 12 * (uint64_t)tracks;
    uint64_t end = start + 4 * ((uint64_t)indexes + 1);
    if (end > extent) return m;
    uint32_t prev = cine_le32(p + (size_t)start) & ~UINT32_C(1);
    if (prev < end) return m;
    for (uint32_t i = 1; i <= indexes; ++i) {
        uint32_t next = cine_le32(p + (size_t)(start + 4 * (uint64_t)i)) &
                        ~UINT32_C(1);
        if (next <= prev || next > extent || next - prev > largest) return m;
        prev = next;
    }
    if (prev != extent) return m;
    m.valid = D2R_CINE_BINK_EXACT_TOTAL_FRAMES;
    m.total_frames = count;
    uint32_t mode = cine_le32(p + 36) & UINT32_C(0x70000000);
    unsigned code = mode >> 28;
    if (code > 5) return m;
    unsigned sx = code >= 3 ? 2 : 1;
    unsigned sy = code == 1 || code == 2 || code == 4 || code == 5 ? 2 : 1;
    if ((uint64_t)w * sx > INT32_MAX || (uint64_t)h * sy > INT32_MAX)
        return m;
    m.valid |= D2R_CINE_BINK_HEADER_MODE_VERIFIED;
    m.header_dimension_mode = mode;
    return m;
}

/* Decoder acceptance is independent of structural header acceptance. */
static void cine_cache_bink_metadata(d2r_cine *c) {
    c->bink_metadata = (d2r_cine_bink_metadata){.header_dimension_mode = UINT32_MAX};
    if (!c->src || !c->fmt || !c->fmt->iformat ||
        strcmp(c->fmt->iformat->name, "bink") || !c->vctx ||
        c->vctx->codec_id != AV_CODEC_ID_BINKVIDEO) return;
    const uint8_t *p = c->src->data;
    d2r_cine_bink_metadata m = cine_bink_metadata(p, (size_t)c->src->size);
    if (!m.valid || c->vctx->codec_tag != cine_le32(p) ||
        c->vctx->width != (int)cine_le32(p + 20) ||
        c->vctx->height != (int)cine_le32(p + 24)) return;
    /* BIKf/g/h/i header +28/+32 is frames per second. Require the
     * installed demuxer to confirm its exact reciprocal and frame ticks.
     * UINT32 * positive INT32 fits uint64_t even at both limits. Never
     * accept a rounded av_reduce/guessed-fps result as exact provenance. */
    if (c->vs >= 0 && (unsigned)c->vs < c->fmt->nb_streams &&
        c->fmt->streams && c->fmt->streams[c->vs]) {
        const AVStream *st = c->fmt->streams[c->vs];
        uint32_t num = cine_le32(p + 28), den = cine_le32(p + 32);
        if (st->time_base.num > 0 && st->time_base.den > 0 &&
            st->duration == (int64_t)m.total_frames &&
            (uint64_t)num * (uint32_t)st->time_base.num ==
            (uint64_t)den * (uint32_t)st->time_base.den) {
            m.valid |= D2R_CINE_BINK_EXACT_RATE;
            m.rate_num = num;
            m.rate_den = den;
        }
    }
    c->bink_metadata = m;
}

int d2r_cine_get_bink_metadata(const d2r_cine *c,
                              d2r_cine_bink_metadata *out) {
    if (!out) return -1;
    *out = (d2r_cine_bink_metadata){.header_dimension_mode = UINT32_MAX};
    if (!c || !(c->bink_metadata.valid & D2R_CINE_BINK_EXACT_TOTAL_FRAMES))
        return -1;
    *out = c->bink_metadata;
    return 0;
}

static void cine_seterr(d2r_cine *c, const char *what, int averr) {
    if (!c) return;
    if (averr == 0) snprintf(c->err, sizeof c->err, "%s", what);
    else snprintf(c->err, sizeof c->err, "%s: %s", what, av_err2str(averr));
}

static int grow(void **p, size_t *cap, size_t need) {
    if (*cap >= need) return 0;
    size_t ncap = *cap ? *cap : 64;
    while (ncap < need) ncap *= 2;
    void *np = realloc(*p, ncap);
    if (!np) return -1;
    *p = np;
    *cap = ncap;
    return 0;
}

int d2r_cine_open_memory(d2r_cine **out, const uint8_t *bytes, size_t len,
                         char *err, size_t errlen) {
    if (err && errlen) err[0] = '\0';
    if (!out || !bytes || len == 0) {
        if (err) snprintf(err, errlen, "cine: bad arguments");
        return -1;
    }
    *out = NULL;

    d2r_cine *c = calloc(1, sizeof *c);
    if (!c) {
        if (err) snprintf(err, errlen, "cine: out of memory");
        return -1;
    }

    c->src = d2r_cine_memsrc_create(bytes, len);
    unsigned char *avio_buf = av_malloc(256 * 1024);
    if (!c->src || !avio_buf) {
        if (err) snprintf(err, errlen, "cine: out of memory");
        goto fail;
    }
    c->avio = avio_alloc_context(avio_buf, 256 * 1024, 0, c->src,
                                 d2r_cine_avio_read, NULL,
                                 d2r_cine_memsrc_seek);
    if (!c->avio) {
        if (err) snprintf(err, errlen, "cine: avio_alloc_context failed");
        goto fail;
    }

    c->fmt = avformat_alloc_context();
    if (!c->fmt) {
        if (err) snprintf(err, errlen, "cine: avformat_alloc_context failed");
        goto fail;
    }
    c->fmt->pb = c->avio;
    int rc = avformat_open_input(&c->fmt, NULL, NULL, NULL);
    if (rc < 0) {
        c->fmt = NULL;                     /* open_input frees on failure */
        if (err) snprintf(err, errlen, "cine: not a video stream (%s)",
                          av_err2str(rc));
        goto fail;
    }
    if (avformat_find_stream_info(c->fmt, NULL) < 0) {
        if (err) snprintf(err, errlen, "cine: no decodable streams");
        goto fail;
    }

    /* one video stream, one optional audio stream */
    c->vs = av_find_best_stream(c->fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (c->vs < 0) {
        if (err) snprintf(err, errlen, "cine: no video stream");
        goto fail;
    }
    c->as = av_find_best_stream(c->fmt, AVMEDIA_TYPE_AUDIO, -1, c->vs,
                                NULL, 0);

    AVStream *vst = c->fmt->streams[c->vs];
    const AVCodec *vdec = avcodec_find_decoder(vst->codecpar->codec_id);
    if (!vdec) {
        if (err) snprintf(err, errlen, "cine: no decoder for codec %u",
                          (unsigned)vst->codecpar->codec_id);
        goto fail;
    }
    c->vctx = avcodec_alloc_context3(vdec);
    if (!c->vctx || avcodec_parameters_to_context(c->vctx, vst->codecpar) < 0 ||
        avcodec_open2(c->vctx, vdec, NULL) < 0) {
        if (err) snprintf(err, errlen, "cine: video decoder init failed");
        goto fail;
    }

    if (c->as >= 0) {
        AVStream *ast = c->fmt->streams[c->as];
        const AVCodec *adec = avcodec_find_decoder(ast->codecpar->codec_id);
        c->actx = adec ? avcodec_alloc_context3(adec) : NULL;
        if (!c->actx ||
            avcodec_parameters_to_context(c->actx, ast->codecpar) < 0 ||
            avcodec_open2(c->actx, adec, NULL) < 0) {
            /* a broken audio stream must not kill video playback */
            c->as = -1;
            if (c->actx) { avcodec_free_context(&c->actx); }
        }
    }

    c->pkt   = av_packet_alloc();
    c->frame = av_frame_alloc();
    if (!c->pkt || !c->frame) {
        if (err) snprintf(err, errlen, "cine: out of memory (av buffers)");
        goto fail;
    }

    /* info */
    d2r_cine_info *in = &c->info;
    memset(in, 0, sizeof *in);
    in->w = c->vctx->width;
    in->h = c->vctx->height;
    AVRational fr = av_guess_frame_rate(c->fmt, vst, NULL);
    in->fps = (fr.num > 0 && fr.den > 0) ? av_q2d(fr) : 0.0;
    in->duration = c->fmt->duration > 0
                 ? (double)c->fmt->duration / (double)AV_TIME_BASE : 0.0;
    in->bytes = (uint64_t)len;
    snprintf(in->vcodec, sizeof in->vcodec, "%s", vdec->name);
    if (c->as >= 0) {
        in->has_audio   = 1;
        in->sample_rate = c->actx->sample_rate;
        in->channels    = c->actx->ch_layout.nb_channels;
        snprintf(in->acodec, sizeof in->acodec, "%s",
                 c->actx->codec->name);
    }

    /* video -> RGBA (d2r 0xAABBGGRR values on LE) */
    c->sws = sws_getContext(in->w, in->h, c->vctx->pix_fmt,
                            in->w, in->h, AV_PIX_FMT_RGBA,
                            SWS_BILINEAR, NULL, NULL, NULL);
    if (!c->sws) {
        if (err) snprintf(err, errlen, "cine: sws context failed");
        goto fail;
    }

    /* audio -> S16 stereo D2R_CINE_AUDIO_RATE (the SDL device format) */
    if (c->as >= 0) {
        AVChannelLayout out_layout;
        av_channel_layout_default(&out_layout, D2R_CINE_AUDIO_CH);
        rc = swr_alloc_set_opts2(&c->swr, &out_layout, AV_SAMPLE_FMT_S16,
                                 D2R_CINE_AUDIO_RATE,
                                 &c->actx->ch_layout, c->actx->sample_fmt,
                                 c->actx->sample_rate, 0, NULL);
        av_channel_layout_uninit(&out_layout);
        if (rc < 0 || swr_init(c->swr) < 0) {
            if (err) snprintf(err, errlen, "cine: swr init failed");
            goto fail;
        }
    }

    cine_cache_bink_metadata(c);
    *out = c;
    return 0;

fail:
    if (err && errlen && !err[0]) snprintf(err, errlen, "cine: open failed");
    d2r_cine_close(c);
    return -1;
}

int d2r_cine_get_info(const d2r_cine *c, d2r_cine_info *out) {
    if (!c || !out) return -1;
    *out = c->info;
    return 0;
}

int d2r_cine_frames(const d2r_cine *c) { return c ? c->frames : 0; }
void d2r_cine_request_skip(d2r_cine *c) { if (c) c->skip = 1; }
int d2r_cine_skip_requested(const d2r_cine *c) { return c ? c->skip : 0; }
const char *d2r_cine_errstr(const d2r_cine *c) {
    return c ? c->err : "cine: null";
}

void d2r_cine_close(d2r_cine *c) {
    if (!c) return;
    if (c->sws)   sws_freeContext(c->sws);
    if (c->swr)   swr_free(&c->swr);
    if (c->vctx)  avcodec_free_context(&c->vctx);
    if (c->actx)  avcodec_free_context(&c->actx);
    if (c->pkt)   av_packet_free(&c->pkt);
    if (c->frame) av_frame_free(&c->frame);
    if (c->fmt)   avformat_close_input(&c->fmt);
    /* open_input left our custom pb alone; drop its buffer + context */
    if (c->avio) {
        av_freep(&c->avio->buffer);
        avio_context_free(&c->avio);
    }
    d2r_cine_memsrc_free(c->src);
    free(c->rgba);
    free(c->pcm);
    free(c);
}

/* Convert one decoded video frame into the RGBA output buffer. */
static int cine_convert_video(d2r_cine *c) {
    AVFrame *f = c->frame;
    int w = c->vctx->width, h = c->vctx->height;
    if (w <= 0 || h <= 0) return -1;
    if (grow((void **)&c->rgba, &c->rgba_cap,
             (size_t)w * (size_t)h * 4)) return -1;
    const uint8_t *src[4] = { f->data[0], f->data[1], f->data[2], f->data[3] };
    int stride[4] = { f->linesize[0], f->linesize[1],
                      f->linesize[2], f->linesize[3] };
    uint8_t *dst[4] = { c->rgba, NULL, NULL, NULL };
    int dst_stride[4] = { w * 4, 0, 0, 0 };
    return sws_scale(c->sws, src, stride, 0, h, dst, dst_stride) == h ? 0 : -1;
}

/* Resample one decoded audio frame; appends to the PCM ring (single
 * consumer: pcm_n is consumed by the caller of d2r_cine_next). */
static int cine_convert_audio(d2r_cine *c) {
    int in_n = c->frame->nb_samples;
    if (in_n <= 0) return 0;
    int bound = swr_get_out_samples(c->swr, in_n);
    if (bound <= 0) bound = in_n;          /* same-rate streams: 1:1 */

    /* direct convert into the growable tail … */
    if (grow((void **)&c->pcm, &c->pcm_cap,
             (size_t)(c->pcm_n + bound) * D2R_CINE_AUDIO_CH * sizeof(int16_t)))
        return -1;
    uint8_t *out = (uint8_t *)(c->pcm +
                               (size_t)c->pcm_n * D2R_CINE_AUDIO_CH);
    int got = swr_convert(c->swr, &out, bound,
                          (const uint8_t **)c->frame->extended_data, in_n);
    if (got < 0) return -1;
    c->pcm_n += got;

    /* … then drain the resampler's delay into a stack scratch buffer */
    int16_t scratch[4096 * D2R_CINE_AUDIO_CH];
    for (;;) {
        uint8_t *sout = (uint8_t *)scratch;
        int more = swr_convert(c->swr, &sout, 4096, NULL, 0);
        if (more < 0) return -1;
        if (more == 0) break;
        if (grow((void **)&c->pcm, &c->pcm_cap,
                 (size_t)(c->pcm_n + more) * D2R_CINE_AUDIO_CH *
                     sizeof(int16_t))) return -1;
        memcpy(c->pcm + (size_t)c->pcm_n * D2R_CINE_AUDIO_CH,
               scratch, (size_t)more * D2R_CINE_AUDIO_CH * sizeof(int16_t));
        c->pcm_n += more;
    }
    return 0;
}

int d2r_cine_next(d2r_cine *c, int *kind,
                  const uint8_t **rgba, double *pts,
                  const int16_t **samples, int *n) {
    if (!c || !kind || !rgba || !pts || !samples || !n) return D2R_CINE_ERROR;
    *kind    = D2R_CINE_EOF;
    *rgba    = NULL;
    *pts     = 0.0;
    *samples = NULL;
    *n       = 0;

    if (c->skip) return D2R_CINE_EOF;

    AVRational vtb = c->fmt->streams[c->vs]->time_base;
    double sec_per_tb = av_q2d(vtb);

    for (;;) {
        /* 1. anything already decoded in the codecs? */
        if (c->vctx && !c->vdrained) {
            int rc = avcodec_receive_frame(c->vctx, c->frame);
            if (rc == 0) {
                if (cine_convert_video(c) == 0) {
                    c->frames++;
                    c->errs = 0;
                    *kind = D2R_CINE_VIDEO;
                    *rgba = c->rgba;
                    /* Prefer the decoder's own timestamp; fall back to
                     * counting frames from the last packet pts (Bink and
                     * Smacker have one frame per packet, 1 tick each). */
                    int64_t ts = c->frame->best_effort_timestamp;
                    if (ts == AV_NOPTS_VALUE) ts = c->vpts;
                    *pts = ts != AV_NOPTS_VALUE
                         ? (double)ts * sec_per_tb : 0.0;
                    if (ts != AV_NOPTS_VALUE) c->vpts = ts + 1;
                    return D2R_CINE_VIDEO;
                }
                if (++c->errs > 32) {
                    cine_seterr(c, "cine: video convert failed", 0);
                    return D2R_CINE_ERROR;
                }
                continue;
            }
            if (rc == AVERROR_EOF) c->vdrained = 1;
            else if (rc != AVERROR(EAGAIN) && ++c->errs > 32) {
                cine_seterr(c, "cine: video decode failed", rc);
                return D2R_CINE_ERROR;
            }
        }
        if (c->actx && !c->adrained) {
            int rc = avcodec_receive_frame(c->actx, c->frame);
            if (rc == 0) {
                if (cine_convert_audio(c) == 0 && c->pcm_n > 0) {
                    c->errs = 0;
                    *kind    = D2R_CINE_AUDIO;
                    *samples = c->pcm;
                    *n       = c->pcm_n;
                    c->pcm_n = 0;
                    return D2R_CINE_AUDIO;
                }
                if (++c->errs > 32) {
                    cine_seterr(c, "cine: audio convert failed", 0);
                    return D2R_CINE_ERROR;
                }
                continue;
            }
            if (rc == AVERROR_EOF) c->adrained = 1;
            else if (rc != AVERROR(EAGAIN) && ++c->errs > 32) {
                cine_seterr(c, "cine: audio decode failed", rc);
                return D2R_CINE_ERROR;
            }
        }
        if (c->eos) {
            /* flush packets sent: after EOF a decoder yields its delayed
             * frames, then AVERROR_EOF (drained). EAGAIN after a flush
             * cannot recur, so treat it as drained too. */
            if (c->vctx) c->vdrained = 1;
            if (c->actx) c->adrained = 1;
            return D2R_CINE_EOF;
        }

        /* 2. pull the next packet */
        int rc = av_read_frame(c->fmt, c->pkt);
        if (rc < 0) {
            if (rc != AVERROR_EOF) {
                cine_seterr(c, "cine: read failed", rc);
                return D2R_CINE_ERROR;
            }
            c->eos = 1;
            if (c->vctx) avcodec_send_packet(c->vctx, NULL);
            if (c->actx) avcodec_send_packet(c->actx, NULL);
            continue;
        }
        if (c->pkt->stream_index == c->vs) {
            if (c->pkt->pts != AV_NOPTS_VALUE) c->vpts = c->pkt->pts;
            else if (c->vpts == AV_NOPTS_VALUE) c->vpts = 0;
            rc = avcodec_send_packet(c->vctx, c->pkt);
            if (rc < 0 && rc != AVERROR(EAGAIN) && ++c->errs > 32) {
                cine_seterr(c, "cine: video packet rejected", rc);
                av_packet_unref(c->pkt);
                return D2R_CINE_ERROR;
            }
        } else if (c->actx && c->pkt->stream_index == c->as) {
            rc = avcodec_send_packet(c->actx, c->pkt);
            if (rc < 0 && rc != AVERROR(EAGAIN) && ++c->errs > 32) {
                cine_seterr(c, "cine: audio packet rejected", rc);
                av_packet_unref(c->pkt);
                return D2R_CINE_ERROR;
            }
        }
        av_packet_unref(c->pkt);
    }
}

/* ================================================================== *
 * 3. Letterbox fit + blit (pure)
 * ================================================================== */

void d2r_cine_fit(int dst_w, int dst_h, int src_w, int src_h,
                  int *x, int *y, int *w, int *h) {
    if (!x || !y || !w || !h) return;
    *x = *y = *w = *h = 0;
    if (dst_w <= 0 || dst_h <= 0 || src_w <= 0 || src_h <= 0) return;

    double sx = (double)dst_w / (double)src_w;
    double sy = (double)dst_h / (double)src_h;
    double s  = sx < sy ? sx : sy;
    if (s >= 1.0) s = (double)(int)s;      /* integer upscale, like the host */

    int fw = (int)((double)src_w * s);
    int fh = (int)((double)src_h * s);
    if (fw > dst_w) fw = dst_w;
    if (fh > dst_h) fh = dst_h;
    *w = fw;
    *h = fh;
    *x = (dst_w - fw) / 2;
    *y = (dst_h - fh) / 2;
}

void d2r_cine_blit(uint32_t *dst, int dst_w, int dst_h,
                   const uint8_t *rgba, int src_w, int src_h) {
    if (!dst || !rgba) return;
    int x, y, w, h;
    d2r_cine_fit(dst_w, dst_h, src_w, src_h, &x, &y, &w, &h);
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; j++) {
        int sy = (int)((int64_t)j * src_h / h);
        /* rgba is a byte buffer with no alignment promise: copy pixels
         * with memcpy, never through a uint32_t pointer. */
        const uint8_t *srow = rgba + (size_t)sy * (size_t)src_w * 4;
        uint32_t *drow = dst + (size_t)(y + j) * (size_t)dst_w + x;
        for (int i = 0; i < w; i++) {
            int sx = (int)((int64_t)i * src_w / w);
            memcpy(&drow[i], srow + (size_t)sx * 4, sizeof drow[i]);
        }
    }
}

/* ================================================================== *
 * 4. build/d2r_cine — the player CLI (SDL3 host present + audio)
 * ================================================================== */
#ifdef D2R_CINE_CLI

#include "host_video.h"
#include "d2r/mpq.h"

#include <SDL3/SDL.h>
#include <math.h>

typedef struct {
    FILE    *f;
    uint32_t bytes;          /* total PCM bytes written (patched into hdr) */
    double   sumsq;          /* RMS accumulator (samples / 32768)          */
    uint64_t count;
} wav_t;

/* --fit double: vertical integer stretch to the mode height
 * (640x240 -> 640x480), horizontal 1:1, centered. The default is the
 * letterboxed d2r_cine_blit. */
static void blit_fit(uint32_t *dst, int dw, int dh, const uint8_t *rgba,
                     int sw, int sh, int double_v) {
    if (!double_v) {
        d2r_cine_blit(dst, dw, dh, rgba, sw, sh);
        return;
    }
    int vy = dh >= sh ? dh / sh : 1;
    int h = sh * vy, y = (dh - h) / 2;
    int w = sw < dw ? sw : dw, x = (dw - w) / 2;
    for (int j = 0; j < h; j++) {
        int sy = j / vy;
        const uint8_t *srow = rgba + (size_t)sy * sw * 4;
        uint32_t *drow = dst + (size_t)(y + j) * dw + x;
        memcpy(drow, srow, (size_t)w * 4);
    }
}

static int wav_open(wav_t *w, const char *path) {
    memset(w, 0, sizeof *w);
    w->f = fopen(path, "wb");
    if (!w->f) return 0;
    uint16_t fmt_pcm = 1, ch = D2R_CINE_AUDIO_CH, bits = 16, align = ch * 2;
    uint32_t rate = D2R_CINE_AUDIO_RATE, byte_rate = rate * align;
    int ok = fwrite("RIFF\0\0\0\0WAVEfmt ", 1, 16, w->f) == 16
          && fwrite(&(uint32_t){ 16 }, 4, 1, w->f) == 1
          && fwrite(&fmt_pcm, 2, 1, w->f) == 1
          && fwrite(&ch, 2, 1, w->f) == 1
          && fwrite(&rate, 4, 1, w->f) == 1
          && fwrite(&byte_rate, 4, 1, w->f) == 1
          && fwrite(&align, 2, 1, w->f) == 1
          && fwrite(&bits, 2, 1, w->f) == 1
          && fwrite("data\0\0\0\0", 1, 8, w->f) == 8;
    if (!ok) { fclose(w->f); w->f = NULL; }
    return ok;
}

static void wav_write(wav_t *w, const int16_t *s, int nframes) {
    size_t n = (size_t)nframes * D2R_CINE_AUDIO_CH;
    if (!w->f || fwrite(s, sizeof(int16_t), n, w->f) != n) return;
    for (size_t i = 0; i < n; i++) {
        double v = s[i] / 32768.0;
        w->sumsq += v * v;
    }
    w->count += n;
    w->bytes += (uint32_t)(n * sizeof(int16_t));
}

static void wav_close(wav_t *w) {
    if (!w->f) return;
    uint32_t riff = 36u + w->bytes;        /* little-endian box; LE targets */
    fseek(w->f, 4, SEEK_SET);
    fwrite(&riff, 4, 1, w->f);
    fseek(w->f, 40, SEEK_SET);
    fwrite(&w->bytes, 4, 1, w->f);
    fclose(w->f);
    w->f = NULL;
}

static void usage(FILE *out, const char *argv0) {
    fprintf(out,
        "usage: %s --mpq-dir DIR --video NAME [options]\n"
        "  --list                 list .bik/.smk in d2video.mpq/d2xvideo.mpq\n"
        "  --frames N             stop after N video frames\n"
        "  --screenshot FILE.ppm  save after frame N (needs --frames)\n"
        "  --audio-dump FILE.wav  write resampled audio (S16 %d Hz %d ch)\n"
        "  --skip                 skip immediately (ESC/click in window mode)\n"
        "  --skip-after N         press skip after N frames (tests --skip)\n"
        "  --nopace               decode as fast as possible (headless)\n"
        "  --fit letterbox|double present letterboxed-centered (default) or\n"
        "                         line-doubled vertically (640x240 -> 640x480)\n"
        "  --mode WxH             game mode (default 640x480, letterboxed)\n"
        "  --window WxH           window size (default 2x mode)\n"
        "  --novsync              disable renderer vsync\n",
        argv0, D2R_CINE_AUDIO_RATE, D2R_CINE_AUDIO_CH);
}

static int name_is_video(const char *n) {
    size_t l = strlen(n);
    return l >= 4 && (!strcasecmp(n + l - 4, ".bik") ||
                      !strcasecmp(n + l - 4, ".smk"));
}

static int list_videos(const char *dir) {
    static const char *const arcs[] = { "d2video.mpq", "d2xvideo.mpq" };
    int found = 0;
    for (size_t i = 0; i < sizeof arcs / sizeof arcs[0]; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, arcs[i]);
        d2r_mpq_archive *a = NULL;
        if (d2r_mpq_open(&a, path) != D2R_MPQ_OK) {
            printf("%s: not found\n", path);
            continue;
        }
        d2r_mpq_enum *e = NULL;
        if (d2r_mpq_enum_open(&e, a) != D2R_MPQ_OK) {
            printf("%s: no listfile\n", path);
            d2r_mpq_close(a);
            continue;
        }
        printf("%s:\n", path);
        const char *name;
        while ((name = d2r_mpq_enum_next(e)) != NULL) {
            if (!name_is_video(name)) continue;
            uint64_t sz = 0;
            d2r_mpq_file_size(a, name, &sz);
            printf("  %-44s %12llu bytes\n", name, (unsigned long long)sz);
            found++;
        }
        d2r_mpq_enum_close(e);
        d2r_mpq_close(a);
    }
    printf("%d video file(s)\n", found);
    return found ? 0 : 1;
}

int main(int argc, char **argv) {
    const char *mpq_dir = NULL, *video = NULL, *shot = NULL, *dump = NULL;
    int frame_limit = 0, shot_after = -1, skip_after = -1;
    int do_list = 0, immediate_skip = 0, pace = 1, vsync = 1, fit_double = 0;
    int mode_w = 640, mode_h = 480, win_w = 0, win_h = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--mpq-dir")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            mpq_dir = argv[i];
        } else if (!strcmp(argv[i], "--video")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            video = argv[i];
        } else if (!strcmp(argv[i], "--list")) {
            do_list = 1;
        } else if (!strcmp(argv[i], "--frames")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            frame_limit = atoi(argv[i]);
        } else if (!strcmp(argv[i], "--screenshot")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            shot = argv[i];
        } else if (!strcmp(argv[i], "--audio-dump")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            dump = argv[i];
        } else if (!strcmp(argv[i], "--skip")) {
            immediate_skip = 1;
        } else if (!strcmp(argv[i], "--skip-after")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            skip_after = atoi(argv[i]);
        } else if (!strcmp(argv[i], "--nopace")) {
            pace = 0;
        } else if (!strcmp(argv[i], "--mode")) {
            if (++i >= argc || sscanf(argv[i], "%dx%d", &mode_w, &mode_h) != 2
                || mode_w <= 0 || mode_h <= 0) {
                usage(stderr, argv[0]); return 2;
            }
        } else if (!strcmp(argv[i], "--window")) {
            if (++i >= argc || sscanf(argv[i], "%dx%d", &win_w, &win_h) != 2
                || win_w <= 0 || win_h <= 0) {
                usage(stderr, argv[0]); return 2;
            }
        } else if (!strcmp(argv[i], "--fit")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            if (!strcmp(argv[i], "double")) fit_double = 1;
            else if (strcmp(argv[i], "letterbox")) {
                fprintf(stderr, "d2r_cine: --fit must be letterbox|double\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--novsync")) {
            vsync = 0;
        } else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            usage(stdout, argv[0]);
            return 0;
        } else {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            usage(stderr, argv[0]);
            return 2;
        }
    }

    if (do_list) return list_videos(mpq_dir ? mpq_dir : "priv/game/1.14d");
    if (!mpq_dir || !video) { usage(stderr, argv[0]); return 2; }
    if (shot && frame_limit <= 0) {
        fprintf(stderr, "d2r_cine: --screenshot needs --frames N\n");
        return 2;
    }
    shot_after = frame_limit;

    /* --- MPQ stack (later mounts win, patch_d2.mpq last like Storm) --- */
    d2r_mpq_stack *stack = NULL;
    if (d2r_mpq_stack_create(&stack) != D2R_MPQ_OK) {
        fprintf(stderr, "d2r_cine: stack create failed\n");
        return 1;
    }
    static const char *const arcs[] = { "d2data.mpq", "d2exp.mpq",
                                        "d2video.mpq", "d2xvideo.mpq",
                                        "patch_d2.mpq" };
    for (size_t i = 0; i < sizeof arcs / sizeof arcs[0]; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", mpq_dir, arcs[i]);
        if (d2r_mpq_stack_push(stack, path) != D2R_MPQ_OK)
            fprintf(stderr, "d2r_cine: warning: %s not mounted\n", path);
    }

    uint8_t *bytes = NULL;
    uint64_t len = 0;
    if (d2r_mpq_stack_read(stack, video, &bytes, &len) != D2R_MPQ_OK) {
        fprintf(stderr, "d2r_cine: %s not found in the MPQ stack "
                        "(try --list)\n", video);
        d2r_mpq_stack_destroy(stack);
        return 1;
    }

    /* --- decode handle over the in-memory bytes (no temp files) --- */
    char err[256];
    d2r_cine *cine = NULL;
    if (d2r_cine_open_memory(&cine, bytes, (size_t)len, err, sizeof err)) {
        fprintf(stderr, "d2r_cine: %s\n", err);
        free(bytes);
        d2r_mpq_stack_destroy(stack);
        return 1;
    }
    d2r_cine_info info;
    d2r_cine_get_info(cine, &info);
    printf("d2r_cine: %s (%llu bytes)\n", video, (unsigned long long)len);
    printf("  video: %s %dx%d @ %.3f fps, duration %.2f s\n", info.vcodec,
           info.w, info.h, info.fps, info.duration);
    printf("  audio: %s\n", info.has_audio
           ? "present (see dump header)" : "none");
    if (immediate_skip) d2r_cine_request_skip(cine);

    /* --- SDL3 host: window + renderer (offscreen-capable) --- */
    d2r_sdl_video *vid = d2r_sdl_video_create("d2r_cine", mode_w, mode_h,
                                              win_w, win_h, err, sizeof err);
    if (!vid) {
        fprintf(stderr, "d2r_cine: %s\n", err);
        d2r_cine_close(cine);
        free(bytes);
        d2r_mpq_stack_destroy(stack);
        return 1;
    }
    if (!d2r_sdl_video_init_renderer(vid, vsync, err, sizeof err)) {
        fprintf(stderr, "d2r_cine: %s\n", err);
        d2r_sdl_video_destroy(vid);
        d2r_cine_close(cine);
        free(bytes);
        d2r_mpq_stack_destroy(stack);
        return 1;
    }
    d2r_video_backend *vb = d2r_sdl_video_backend(vid);
    int surf = vb->create_surface(vb->ctx, (uint32_t)mode_w,
                                  (uint32_t)mode_h);
    uint32_t *shadow =
        malloc(sizeof(uint32_t) * (size_t)mode_w * (size_t)mode_h);
    if (!surf || !shadow) {
        fprintf(stderr, "d2r_cine: surface alloc failed\n");
        free(shadow);
        if (surf) vb->destroy_surface(vb->ctx, surf);
        d2r_sdl_video_shutdown_renderer(vid);
        d2r_sdl_video_destroy(vid);
        d2r_cine_close(cine);
        free(bytes);
        d2r_mpq_stack_destroy(stack);
        return 1;
    }
    for (size_t i = 0; i < (size_t)mode_w * (size_t)mode_h; i++)
        shadow[i] = 0xFF000000u;           /* opaque black letterbox bars */
    d2r_rect full = { 0, 0, (uint32_t)mode_w, (uint32_t)mode_h };

    SDL_AudioStream *astream = NULL;
    int warned_noaudio = 0;
    wav_t wav;
    int have_wav = 0;
    if (dump && wav_open(&wav, dump)) have_wav = 1;
    else if (dump) fprintf(stderr, "d2r_cine: cannot write %s\n", dump);

    uint32_t t0 = 0;
    int have_t0 = 0, skipped = 0, rc;
    int kind;
    const uint8_t *rgba;
    double pts;
    double last_pts = -1.0;
    const int16_t *samples;
    int n;

    while ((rc = d2r_cine_next(cine, &kind, &rgba, &pts, &samples, &n)) !=
           D2R_CINE_EOF) {
        if (rc == D2R_CINE_ERROR) {
            fprintf(stderr, "d2r_cine: %s\n", d2r_cine_errstr(cine));
            break;
        }
        if (kind == D2R_CINE_VIDEO) {
            int fi = d2r_cine_frames(cine);
            if (skip_after >= 0 && fi == skip_after)
                d2r_cine_request_skip(cine);

            SDL_Event ev;                  /* skip on keypress / click */
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_KEY_DOWN ||
                    ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                    ev.type == SDL_EVENT_QUIT ||
                    ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    d2r_cine_request_skip(cine);
            }

            blit_fit(shadow, mode_w, mode_h, rgba, info.w, info.h,
                     fit_double);
            vb->upload_indices(vb->ctx, surf, shadow, (uint32_t)mode_w,
                               &full);
            vb->present(vb->ctx, surf);

            if (fi == shot_after && shot &&
                !d2r_sdl_video_save_screenshot(vid, shot))
                fprintf(stderr, "d2r_cine: screenshot failed\n");

            if (frame_limit > 0 && fi >= frame_limit)
                d2r_cine_request_skip(cine);

            if (pace && pts > 0.0) {       /* timing by PTS */
                if (!have_t0) { t0 = SDL_GetTicks(); have_t0 = 1; }
                uint32_t target = t0 + (uint32_t)(pts * 1000.0);
                uint32_t now = SDL_GetTicks();
                if (target > now) SDL_Delay(target - now);
            }
        } else if (kind == D2R_CINE_AUDIO) {
            if (have_wav) wav_write(&wav, samples, n);
            if (!astream) {
                /* d2r_sdl_video_create inits VIDEO only */
                SDL_InitSubSystem(SDL_INIT_AUDIO);
                SDL_AudioSpec want = { SDL_AUDIO_S16, D2R_CINE_AUDIO_CH,
                                       D2R_CINE_AUDIO_RATE };
                astream = SDL_OpenAudioDeviceStream(
                    SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want, NULL, NULL);
                if (astream) SDL_ResumeAudioStreamDevice(astream);
                else if (!warned_noaudio++) {
                    fprintf(stderr, "d2r_cine: no audio device (%s) — "
                                    "playing silent\n", SDL_GetError());
                }
            }
            if (astream)
                SDL_PutAudioStreamData(astream, samples,
                                       (size_t)n * D2R_CINE_AUDIO_CH *
                                           sizeof(int16_t));
        }
        if (kind == D2R_CINE_VIDEO) last_pts = pts;
    }

    skipped = d2r_cine_skip_requested(cine);
    int played = d2r_cine_frames(cine);

    if (have_wav) {
        wav_close(&wav);
        double rms = wav.count
                   ? sqrt(wav.sumsq / (double)wav.count) : 0.0;
        printf("d2r_cine: audio-dump %u bytes (%.2f s), RMS %.4f %s\n",
               wav.bytes,
               (double)wav.count / D2R_CINE_AUDIO_CH / D2R_CINE_AUDIO_RATE,
               rms, rms > 0.001 ? "(non-silent)" : "(SILENT?)");
    }
    printf("d2r_cine: done — %d frame(s) decoded, last video pts %.2f s%s\n",
           played, last_pts,
           skipped ? (frame_limit > 0 && played >= frame_limit
                          ? ", stopped at --frames"
                          : ", SKIPPED")
                   : "");

    if (astream) SDL_DestroyAudioStream(astream);
    vb->destroy_surface(vb->ctx, surf);
    free(shadow);
    d2r_sdl_video_shutdown_renderer(vid);
    d2r_sdl_video_destroy(vid);
    d2r_cine_close(cine);
    free(bytes);
    d2r_mpq_stack_destroy(stack);
    return 0;
}

#endif /* D2R_CINE_CLI */
