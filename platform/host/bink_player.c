/* bink_player.c — Streaming Bink (.bik) playback provider via FFmpeg + pread. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "bink_player.h"
#include "d2r/cpu.h"
#include "d2r/dsound_adapters.h"
#include "d2r/winshim.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define BINK_PC             0xFFFFFFF2u
#define BINK_MAX_SLOTS      8u
#define BINK_FILE_HANDLE    0x00800000u
#define BINK_SURF_32        2u
#define BINK_SURF_565       10u
#define BINK_SURF_32R       0x10002u
#define BINK_AUDIO_RATE     48000
#define BINK_AUDIO_CH       2
#define BINK_SUSPEND_GAP_NS 250000000ULL /* 250 ms */

typedef struct bink_stream {
    int               used;
    uint32_t          guest_va;
    d2r_memory       *mem;

    int               fd;
    int64_t           base_off;
    int64_t           stream_size;
    int64_t           pos;

    AVIOContext      *avio;
    AVFormatContext  *fmt;
    AVCodecContext   *vctx;
    AVCodecContext   *actx;
    AVPacket         *pkt;
    AVFrame          *frame;
    struct SwsContext *sws;
    SwrContext       *swr;
    int               vs;
    int               as;

    uint32_t          src_w;
    uint32_t          src_h;
    uint32_t          disp_w;
    uint32_t          disp_h;
    int               interlace_2x;
    uint32_t          frames;
    uint32_t          frame_num;      /* 1-based */
    uint32_t          decoded_frames;
    uint64_t          audio_frames;
    uint32_t          fps_num;
    uint32_t          fps_den;
    uint64_t          frame_ns;
    uint64_t          next_frame_ns;
    uint64_t          last_poll_ns;
    int               eof;
    int               has_bgra;

    uint8_t          *bgra;
    size_t            bgra_cap;
    uint8_t          *tmp_rgba;
    size_t            tmp_rgba_cap;
    int16_t          *pcm;
    size_t            pcm_cap;
} bink_stream;

struct d2r_bink_player {
    pthread_mutex_t lock;
    bink_stream     slots[BINK_MAX_SLOTS];
    uint64_t      (*now_ns_fn)(void *user);
    void           *clock_user;
};

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t default_now_ns(void *user) {
    (void)user;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0u;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static uint64_t player_now_ns(d2r_bink_player *p) {
    if (p && p->now_ns_fn) return p->now_ns_fn(p->clock_user);
    return default_now_ns(NULL);
}

static int pread_exact(int fd, uint8_t *buf, size_t n, int64_t off) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = pread(fd, buf + got, n - got, (off_t)(off + (int64_t)got));
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) break;
        got += (size_t)r;
    }
    return got == n ? 0 : -1;
}

static int bink_avio_read(void *opaque, uint8_t *buf, int buf_size) {
    bink_stream *s = opaque;
    if (!s || s->fd < 0 || !buf || buf_size <= 0) return AVERROR(EINVAL);
    int64_t avail = s->stream_size - s->pos;
    if (avail <= 0) return AVERROR_EOF;
    size_t want = (size_t)(avail < (int64_t)buf_size ? avail : (int64_t)buf_size);
    ssize_t r;
    do {
        r = pread(s->fd, buf, want, (off_t)(s->base_off + s->pos));
    } while (r < 0 && errno == EINTR);
    if (r < 0) return AVERROR(errno ? errno : EIO);
    if (r == 0) return AVERROR_EOF;
    s->pos += r;
    return (int)r;
}

static int64_t bink_avio_seek(void *opaque, int64_t offset, int whence) {
    bink_stream *s = opaque;
    if (!s) return AVERROR(EINVAL);
    if (whence & AVSEEK_SIZE) return s->stream_size;
    int w = whence & ~AVSEEK_SIZE;
    int64_t base = 0;
    switch (w) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = s->pos; break;
    case SEEK_END: base = s->stream_size; break;
    default: return AVERROR(EINVAL);
    }
    if ((offset > 0 && base > s->stream_size - offset) ||
        (offset < 0 && base < -offset))
        return AVERROR(EINVAL);
    int64_t next = base + offset;
    if (next < 0 || next > s->stream_size) return AVERROR(EINVAL);
    s->pos = next;
    return next;
}

static void stream_release(bink_stream *s) {
    if (!s) return;
    if (s->sws)   sws_freeContext(s->sws);
    if (s->swr)   swr_free(&s->swr);
    if (s->vctx)  avcodec_free_context(&s->vctx);
    if (s->actx)  avcodec_free_context(&s->actx);
    if (s->pkt)   av_packet_free(&s->pkt);
    if (s->frame) av_frame_free(&s->frame);
    if (s->fmt)   avformat_close_input(&s->fmt);
    if (s->avio) {
        av_freep(&s->avio->buffer);
        avio_context_free(&s->avio);
    }
    if (s->fd >= 0) close(s->fd);
    if (s->guest_va && s->mem)
        (void)d2r_VirtualFree(s->mem, s->guest_va, 0, D2R_MEM_RELEASE);
    free(s->bgra);
    free(s->tmp_rgba);
    free(s->pcm);
    memset(s, 0, sizeof *s);
    s->fd = -1;
    s->vs = -1;
    s->as = -1;
}

static bink_stream *find_slot(d2r_bink_player *p, d2r_memory *mem, uint32_t obj) {
    if (!p || !obj) return NULL;
    for (uint32_t i = 0; i < BINK_MAX_SLOTS; ++i) {
        bink_stream *s = &p->slots[i];
        if (s->used && s->guest_va == obj && (!mem || s->mem == mem))
            return s;
    }
    return NULL;
}

static void flush_audio_resampler(bink_stream *s) {
    if (!s->swr) return;
    int16_t tail[2048 * BINK_AUDIO_CH];
    for (;;) {
        uint8_t *tout = (uint8_t *)tail;
        int more = swr_convert(s->swr, &tout, 2048, NULL, 0);
        if (more <= 0) break;
        (void)d2r_dsound_aux_push_s16(tail, (uint32_t)more);
        s->audio_frames += (uint64_t)more;
    }
}

static void push_audio_frame(bink_stream *s) {
    if (!s->swr || !s->frame || s->frame->nb_samples <= 0) return;
    int in_n = s->frame->nb_samples;
    int bound = swr_get_out_samples(s->swr, in_n);
    if (bound <= 0) bound = in_n * 2;
    size_t need = (size_t)bound * BINK_AUDIO_CH;
    if (need > s->pcm_cap) {
        int16_t *np = realloc(s->pcm, need * sizeof *np);
        if (!np) return;
        s->pcm = np;
        s->pcm_cap = need;
    }
    uint8_t *out = (uint8_t *)s->pcm;
    int got = swr_convert(s->swr, &out, bound,
                          (const uint8_t **)s->frame->extended_data, in_n);
    if (got > 0) {
        (void)d2r_dsound_aux_push_s16(s->pcm, (uint32_t)got);
        s->audio_frames += (uint64_t)got;
    }
}

static int convert_video_frame(bink_stream *s) {
    if (!s->frame || !s->bgra) return -1;
    enum AVPixelFormat fmt = (enum AVPixelFormat)s->frame->format;
    if (fmt == AV_PIX_FMT_NONE) fmt = AV_PIX_FMT_YUV420P;
    if (!s->sws) {
        uint32_t sws_h = s->interlace_2x ? s->src_h : s->disp_h;
        int sws_flags = (s->disp_w != s->src_w || sws_h != s->src_h)
            ? SWS_BILINEAR : SWS_FAST_BILINEAR;
        s->sws = sws_getContext((int)s->src_w, (int)s->src_h, fmt,
                                (int)s->disp_w, (int)sws_h, AV_PIX_FMT_BGRA,
                                sws_flags, NULL, NULL, NULL);
        if (!s->sws) return -1;
    }
    const uint8_t *src[4] = {
        s->frame->data[0], s->frame->data[1],
        s->frame->data[2], s->frame->data[3]
    };
    int stride[4] = {
        s->frame->linesize[0], s->frame->linesize[1],
        s->frame->linesize[2], s->frame->linesize[3]
    };
    if (s->interlace_2x && s->tmp_rgba) {
        uint8_t *tdst[4] = { s->tmp_rgba, NULL, NULL, NULL };
        int tstride[4] = { (int)(s->disp_w * 4u), 0, 0, 0 };
        int got = sws_scale(s->sws, src, stride, 0, (int)s->src_h, tdst, tstride);
        if (got <= 0) return -1;
        size_t row_bytes = (size_t)s->disp_w * 4u;
        for (uint32_t y = 0; y < s->src_h && (y * 2u + 1u) < s->disp_h; ++y) {
            memcpy(s->bgra + (size_t)(y * 2u) * row_bytes,
                   s->tmp_rgba + (size_t)y * row_bytes, row_bytes);
            memset(s->bgra + (size_t)(y * 2u + 1u) * row_bytes, 0, row_bytes);
        }
    } else {
        uint8_t *dst[4] = { s->bgra, NULL, NULL, NULL };
        int dstride[4] = { (int)(s->disp_w * 4u), 0, 0, 0 };
        int got = sws_scale(s->sws, src, stride, 0, (int)s->src_h, dst, dstride);
        if (got <= 0) return -1;
    }
    s->has_bgra = 1;
    return 0;
}

static uint32_t cb_open(void *ctx, d2r_memory *mem, uint32_t file_arg, uint32_t flags) {
    d2r_bink_player *p = ctx;
    if (!p || !mem || !file_arg) return 0u;

    int fd = -1;
    int64_t base_off = 0;
    int64_t slice_size = 0;

    if (flags & BINK_FILE_HANDLE) {
        if (!d2r_file_dup_slice(file_arg, &fd, &base_off, &slice_size))
            return 0u;
    } else {
        char path[512];
        size_t i = 0;
        for (; i + 1u < sizeof path; ++i) {
            if (!d2r_mem_is_mapped(mem, file_arg + (uint32_t)i, 1u)) {
                path[i] = '\0';
                break;
            }
            path[i] = (char)d2r_load8(mem, file_arg + (uint32_t)i, BINK_PC);
            if (!path[i]) break;
        }
        path[sizeof path - 1u] = '\0';
        if (!path[0]) return 0u;
        uint32_t h = d2r_CreateFileA(path, D2R_GENERIC_READ, 1u /* FILE_SHARE_READ */,
                                     D2R_OPEN_EXISTING, 0u);
        if (h == D2R_INVALID_HANDLE) return 0u;
        int ok = d2r_file_dup_slice(h, &fd, &base_off, &slice_size);
        (void)d2r_CloseHandle(h);
        if (!ok) return 0u;
    }

    uint8_t hdr[44];
    if (slice_size < 44 || pread_exact(fd, hdr, sizeof hdr, base_off) != 0) {
        close(fd);
        return 0u;
    }
    if (memcmp(hdr, "BIK", 3) != 0 ||
        (hdr[3] != 'f' && hdr[3] != 'g' && hdr[3] != 'h' &&
         hdr[3] != 'i' && hdr[3] != 'b' && hdr[3] != 'k')) {
        close(fd);
        return 0u;
    }

    int64_t file_size_plus8 = (int64_t)rd_le32(hdr + 4u) + 8;
    uint32_t frames = rd_le32(hdr + 8u);
    uint32_t width  = rd_le32(hdr + 20u);
    uint32_t height = rd_le32(hdr + 24u);
    uint32_t fps_num = rd_le32(hdr + 28u);
    uint32_t fps_den = rd_le32(hdr + 32u);
    if (width == 0u || width > 4096u || height == 0u || height > 4096u ||
        frames == 0u || frames > 1000000u || file_size_plus8 < 44) {
        close(fd);
        return 0u;
    }
    int64_t stream_size = file_size_plus8 <= slice_size ? file_size_plus8 : slice_size;
    if (!fps_num || !fps_den) { fps_num = 24u; fps_den = 1u; }

    pthread_mutex_lock(&p->lock);
    bink_stream *s = NULL;
    for (uint32_t i = 0; i < BINK_MAX_SLOTS; ++i) {
        if (!p->slots[i].used) {
            s = &p->slots[i];
            memset(s, 0, sizeof *s);
            s->used = 1;
            s->fd = fd;
            s->vs = -1;
            s->as = -1;
            break;
        }
    }
    if (!s) {
        pthread_mutex_unlock(&p->lock);
        close(fd);
        return 0u;
    }

    s->mem = mem;
    s->base_off = base_off;
    s->stream_size = stream_size;
    s->pos = 0;
    s->src_w = width;
    s->src_h = height;
    s->frames = frames;
    s->frame_num = 1u;
    s->fps_num = fps_num;
    s->fps_den = fps_den;

    uint32_t scale_bits = flags & 0x70000000u;
    uint32_t sw = ((scale_bits & 0x40000000u) != 0u) ? 2u : 1u;
    uint32_t sh = ((scale_bits & 0x30000000u) != 0u) ? 2u : 1u;
    s->interlace_2x = (scale_bits == 0x30000000u);
    s->disp_w = width * sw;
    s->disp_h = height * sh;

    uint8_t *avio_buf = av_malloc(64u * 1024u);
    if (!avio_buf) goto fail;
    s->avio = avio_alloc_context(avio_buf, 64 * 1024, 0, s,
                                 bink_avio_read, NULL, bink_avio_seek);
    if (!s->avio) {
        av_free(avio_buf);
        goto fail;
    }
    s->fmt = avformat_alloc_context();
    if (!s->fmt) goto fail;
    s->fmt->pb = s->avio;
    const AVInputFormat *bink_ifmt = av_find_input_format("bink");
    if (avformat_open_input(&s->fmt, NULL, bink_ifmt, NULL) < 0) {
        s->fmt = NULL; /* avformat_open_input frees s->fmt on failure */
        goto fail;
    }
    if (avformat_find_stream_info(s->fmt, NULL) < 0) goto fail;

    s->vs = av_find_best_stream(s->fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (s->vs < 0) goto fail;
    s->as = av_find_best_stream(s->fmt, AVMEDIA_TYPE_AUDIO, -1, s->vs, NULL, 0);

    AVStream *vst = s->fmt->streams[s->vs];
    const AVCodec *vdec = avcodec_find_decoder(vst->codecpar->codec_id);
    if (!vdec) goto fail;
    s->vctx = avcodec_alloc_context3(vdec);
    if (!s->vctx || avcodec_parameters_to_context(s->vctx, vst->codecpar) < 0 ||
        avcodec_open2(s->vctx, vdec, NULL) < 0)
        goto fail;

    if (s->as >= 0) {
        AVStream *ast = s->fmt->streams[s->as];
        const AVCodec *adec = avcodec_find_decoder(ast->codecpar->codec_id);
        s->actx = adec ? avcodec_alloc_context3(adec) : NULL;
        if (!s->actx ||
            avcodec_parameters_to_context(s->actx, ast->codecpar) < 0 ||
            avcodec_open2(s->actx, adec, NULL) < 0) {
            if (s->actx) avcodec_free_context(&s->actx);
            s->as = -1;
        } else {
            AVChannelLayout out_layout;
            av_channel_layout_default(&out_layout, BINK_AUDIO_CH);
            int rc = swr_alloc_set_opts2(&s->swr, &out_layout, AV_SAMPLE_FMT_S16,
                                         BINK_AUDIO_RATE,
                                         &s->actx->ch_layout, s->actx->sample_fmt,
                                         s->actx->sample_rate, 0, NULL);
            av_channel_layout_uninit(&out_layout);
            if (rc < 0 || !s->swr || swr_init(s->swr) < 0) {
                if (s->swr) swr_free(&s->swr);
                avcodec_free_context(&s->actx);
                s->as = -1;
            }
        }
    }

    s->pkt = av_packet_alloc();
    s->frame = av_frame_alloc();
    if (!s->pkt || !s->frame) goto fail;

    uint32_t sws_h = s->interlace_2x ? s->src_h : s->disp_h;
    int sws_flags = (s->disp_w != s->src_w || sws_h != s->src_h)
        ? SWS_BILINEAR : SWS_FAST_BILINEAR;
    enum AVPixelFormat vfmt = s->vctx->pix_fmt != AV_PIX_FMT_NONE
        ? s->vctx->pix_fmt : AV_PIX_FMT_YUV420P;
    s->sws = sws_getContext((int)s->src_w, (int)s->src_h, vfmt,
                            (int)s->disp_w, (int)sws_h, AV_PIX_FMT_BGRA,
                            sws_flags, NULL, NULL, NULL);
    if (!s->sws) goto fail;

    s->bgra_cap = (size_t)s->disp_w * (size_t)s->disp_h * 4u;
    s->bgra = calloc(1, s->bgra_cap);
    if (!s->bgra) goto fail;
    if (s->interlace_2x) {
        s->tmp_rgba_cap = (size_t)s->disp_w * (size_t)s->src_h * 4u;
        s->tmp_rgba = calloc(1, s->tmp_rgba_cap);
        if (!s->tmp_rgba) goto fail;
    }

    s->guest_va = d2r_VirtualAlloc(mem, 0u, 4096u,
                                   D2R_MEM_COMMIT | D2R_MEM_RESERVE,
                                   D2R_PAGE_READWRITE);
    if (!s->guest_va) goto fail;

    d2r_store32(mem, s->guest_va + 0u,  s->disp_w, BINK_PC);
    d2r_store32(mem, s->guest_va + 4u,  s->disp_h, BINK_PC);
    d2r_store32(mem, s->guest_va + 8u,  s->frames, BINK_PC);
    d2r_store32(mem, s->guest_va + 12u, s->frame_num, BINK_PC);
    d2r_store32(mem, s->guest_va + 16u, 0u, BINK_PC);
    d2r_store32(mem, s->guest_va + 20u, s->fps_num, BINK_PC);
    d2r_store32(mem, s->guest_va + 24u, s->fps_den, BINK_PC);

    double frame_sec = (double)s->fps_den / (double)s->fps_num;
    uint64_t fns = (uint64_t)(frame_sec * 1e9);
    if (fns < 16000000ULL) fns = 16000000ULL;
    if (fns > 100000000ULL) fns = 100000000ULL;
    s->frame_ns = fns;
    uint64_t now = player_now_ns(p);
    s->next_frame_ns = now;
    s->last_poll_ns = now;

    d2r_dsound_aux_flush();

    fprintf(stderr, "d2r-bink: open %ux%u %u frames %.2f fps audio=%d\n",
            s->disp_w, s->disp_h, s->frames,
            (double)s->fps_num / (double)s->fps_den, s->as >= 0 ? 1 : 0);

    uint32_t ret_va = s->guest_va;
    pthread_mutex_unlock(&p->lock);
    return ret_va;

fail:
    stream_release(s);
    pthread_mutex_unlock(&p->lock);
    return 0u;
}

static void cb_close(void *ctx, d2r_memory *mem, uint32_t obj) {
    d2r_bink_player *p = ctx;
    d2r_dsound_aux_flush();
    if (!p || !obj) return;
    pthread_mutex_lock(&p->lock);
    bink_stream *s = find_slot(p, mem, obj);
    if (s) {
        fprintf(stderr, "d2r-bink: close frames_decoded=%u audio_frames=%llu\n",
                s->decoded_frames, (unsigned long long)s->audio_frames);
        stream_release(s);
    }
    pthread_mutex_unlock(&p->lock);
}

static int cb_do_frame(void *ctx, d2r_memory *mem, uint32_t obj) {
    d2r_bink_player *p = ctx;
    if (!p || !mem || !obj) return -1;
    pthread_mutex_lock(&p->lock);
    bink_stream *s = find_slot(p, mem, obj);
    if (!s) {
        pthread_mutex_unlock(&p->lock);
        return -1;
    }
    if (s->eof) {
        pthread_mutex_unlock(&p->lock);
        return 0;
    }

    int got_video = 0;
    while (!got_video) {
        int vrc = avcodec_receive_frame(s->vctx, s->frame);
        if (vrc == 0) {
            if (convert_video_frame(s) == 0) s->decoded_frames++;
            av_frame_unref(s->frame);
            got_video = 1;
            break;
        }
        int rrc = av_read_frame(s->fmt, s->pkt);
        if (rrc < 0) {
            (void)avcodec_send_packet(s->vctx, NULL);
            if (avcodec_receive_frame(s->vctx, s->frame) == 0) {
                if (convert_video_frame(s) == 0) s->decoded_frames++;
                av_frame_unref(s->frame);
            } else {
                if (s->actx) {
                    (void)avcodec_send_packet(s->actx, NULL);
                    while (avcodec_receive_frame(s->actx, s->frame) == 0) {
                        push_audio_frame(s);
                        av_frame_unref(s->frame);
                    }
                    flush_audio_resampler(s);
                }
                s->eof = 1;
                s->frame_num = s->frames;
                d2r_store32(mem, obj + 12u, s->frames, BINK_PC);
            }
            break;
        }
        if (s->pkt->stream_index == s->as && s->actx) {
            if (avcodec_send_packet(s->actx, s->pkt) >= 0) {
                while (avcodec_receive_frame(s->actx, s->frame) == 0) {
                    push_audio_frame(s);
                    av_frame_unref(s->frame);
                }
            }
        } else if (s->pkt->stream_index == s->vs) {
            (void)avcodec_send_packet(s->vctx, s->pkt);
        }
        av_packet_unref(s->pkt);
    }

    pthread_mutex_unlock(&p->lock);
    return 0;
}

static int cb_wait(void *ctx, d2r_memory *mem, uint32_t obj) {
    d2r_bink_player *p = ctx;
    if (!p || !mem || !obj) return -1;
    pthread_mutex_lock(&p->lock);
    bink_stream *s = find_slot(p, mem, obj);
    if (!s) {
        pthread_mutex_unlock(&p->lock);
        return -1;
    }
    if (s->eof) {
        pthread_mutex_unlock(&p->lock);
        return 0;
    }
    uint64_t now = player_now_ns(p);
    if (now > s->last_poll_ns) {
        uint64_t dt = now - s->last_poll_ns;
        if (dt > BINK_SUSPEND_GAP_NS)
            s->next_frame_ns += dt;
    }
    s->last_poll_ns = now;
    int wait = (now < s->next_frame_ns) ? 1 : 0;
    pthread_mutex_unlock(&p->lock);
    return wait;
}

static int cb_copy(void *ctx, d2r_memory *mem, uint32_t obj,
                   uint32_t destination, int32_t pitch, uint32_t movie_height,
                   uint32_t x, uint32_t y, uint32_t flags) {
    d2r_bink_player *p = ctx;
    if (!p || !mem || !obj || !destination) return -1;
    pthread_mutex_lock(&p->lock);
    bink_stream *s = find_slot(p, mem, obj);
    if (!s) {
        pthread_mutex_unlock(&p->lock);
        return -1;
    }
    if (!s->has_bgra || !s->bgra || movie_height == 0u || pitch == 0) {
        pthread_mutex_unlock(&p->lock);
        return 0;
    }

    uint32_t rows = s->disp_h < movie_height ? s->disp_h : movie_height;
    uint32_t fmt = flags & 0xFFFFu;
    uint32_t bpp = (fmt == BINK_SURF_565) ? 2u : 4u;
    int64_t abs_pitch = pitch < 0 ? -(int64_t)pitch : (int64_t)pitch;
    uint32_t max_w = (abs_pitch > (int64_t)x * (int64_t)bpp)
        ? (uint32_t)((abs_pitch - (int64_t)x * (int64_t)bpp) / (int64_t)bpp)
        : 0u;
    uint32_t copy_w = s->disp_w < max_w ? s->disp_w : max_w;
    if (copy_w == 0u) {
        pthread_mutex_unlock(&p->lock);
        return 0;
    }

    uint64_t row_end_off = (uint64_t)x * bpp + (uint64_t)copy_w * bpp;
    uint64_t total_span = (uint64_t)(y + rows - 1u) * (uint64_t)abs_pitch + row_end_off;
    uint32_t start_va = destination;
    if (pitch < 0) {
        uint64_t back = (uint64_t)(y + rows - 1u) * (uint64_t)abs_pitch;
        if (back > destination) {
            pthread_mutex_unlock(&p->lock);
            return 0;
        }
        start_va = destination - (uint32_t)back;
    }
    if (total_span > UINT32_MAX || !d2r_mem_is_mapped(mem, start_va, (uint32_t)total_span)) {
        pthread_mutex_unlock(&p->lock);
        return 0;
    }
    uint8_t *base_ptr = (uint8_t *)d2r_mem_host_ptr(mem, start_va, (uint32_t)total_span);
    if (!base_ptr) {
        pthread_mutex_unlock(&p->lock);
        return 0;
    }
    uint8_t *origin_ptr = (pitch < 0)
        ? (base_ptr + (size_t)(y + rows - 1u) * (size_t)abs_pitch)
        : base_ptr;

    for (uint32_t r = 0; r < rows; ++r) {
        const uint8_t *sr = s->bgra + (size_t)r * (size_t)s->disp_w * 4u;
        int64_t dy = (int64_t)(y + r) * (int64_t)pitch;
        uint8_t *dr = origin_ptr + dy + (size_t)x * bpp;
        if (flags == BINK_SURF_32R) {
            for (uint32_t c = 0; c < copy_w; ++c) {
                dr[c * 4u + 0u] = sr[c * 4u + 2u];
                dr[c * 4u + 1u] = sr[c * 4u + 1u];
                dr[c * 4u + 2u] = sr[c * 4u + 0u];
                dr[c * 4u + 3u] = 255u;
            }
        } else if (fmt == BINK_SURF_565) {
            uint16_t *dr16 = (uint16_t *)dr;
            for (uint32_t c = 0; c < copy_w; ++c) {
                uint16_t b5 = (uint16_t)(sr[c * 4u + 0u] >> 3);
                uint16_t g6 = (uint16_t)(sr[c * 4u + 1u] >> 2);
                uint16_t r5 = (uint16_t)(sr[c * 4u + 2u] >> 3);
                dr16[c] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
            }
        } else {
            memcpy(dr, sr, (size_t)copy_w * 4u);
        }
    }
    pthread_mutex_unlock(&p->lock);
    return 0;
}

static int cb_next(void *ctx, d2r_memory *mem, uint32_t obj) {
    d2r_bink_player *p = ctx;
    if (!p || !mem || !obj) return -1;
    pthread_mutex_lock(&p->lock);
    bink_stream *s = find_slot(p, mem, obj);
    if (!s) {
        pthread_mutex_unlock(&p->lock);
        return -1;
    }
    int held_end = 0;
    if (s->eof || s->frame_num >= s->frames) {
        s->frame_num = s->frames;
        held_end = 1;
    } else {
        s->frame_num++;
        d2r_store32(mem, obj + 12u, s->frame_num, BINK_PC);
        uint64_t now = player_now_ns(p);
        s->next_frame_ns += s->frame_ns;
        if (s->next_frame_ns + 2u * s->frame_ns < now)
            s->next_frame_ns = now + s->frame_ns;
        s->last_poll_ns = now;
    }
    pthread_mutex_unlock(&p->lock);
    return held_end;
}

d2r_bink_player *d2r_bink_player_create(void) {
    d2r_bink_player *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    pthread_mutex_init(&p->lock, NULL);
    for (uint32_t i = 0; i < BINK_MAX_SLOTS; ++i) {
        p->slots[i].fd = -1;
        p->slots[i].vs = -1;
        p->slots[i].as = -1;
    }
    return p;
}

void d2r_bink_player_destroy(d2r_bink_player *player) {
    if (!player) return;
    d2r_dsound_aux_flush();
    pthread_mutex_lock(&player->lock);
    for (uint32_t i = 0; i < BINK_MAX_SLOTS; ++i) {
        if (player->slots[i].used) stream_release(&player->slots[i]);
    }
    pthread_mutex_unlock(&player->lock);
    pthread_mutex_destroy(&player->lock);
    free(player);
}

void d2r_bink_player_get_callbacks(d2r_bink_player *player,
                                   d2r_bink_playback *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!player) return;
    out->version = D2R_BINK_PLAYBACK_VERSION;
    out->lifecycle.context = player;
    out->lifecycle.open = cb_open;
    out->lifecycle.close = cb_close;
    out->do_frame = cb_do_frame;
    out->wait = cb_wait;
    out->copy = cb_copy;
    out->next = cb_next;
}

void d2r_bink_player_set_clock(d2r_bink_player *player,
                               uint64_t (*now_ns_fn)(void *user),
                               void *user) {
    if (!player) return;
    pthread_mutex_lock(&player->lock);
    player->now_ns_fn = now_ns_fn;
    player->clock_user = user;
    pthread_mutex_unlock(&player->lock);
}
