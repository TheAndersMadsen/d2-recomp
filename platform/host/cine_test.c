/* cine_test.c — unit tests for the cinematic player's SDL-free core.
 *
 * Covers exactly what can be tested without game data:
 *   1. d2r_cine_memsrc     — the in-memory byte source behind the custom
 *                            AVIOContext: sequential/odd-chunk reads, EOF
 *                            (repeatable 0, not an error), seeks inside and
 *                            outside [0,size] (SET/CUR/END, INT64 overflow),
 *                            AVSEEK_SIZE, failed seeks leave pos unchanged.
 *   2. the same source  —   wrapped in a real FFmpeg AVIOContext with a tiny
 *                            internal buffer, so refill, avio_seek,
 *                            avio_skip, avio_size and read-past-EOF through
 *                            the actual avio layer are all exercised.
 *   3. d2r_cine_fit / _blit — letterbox math (integer upscale floor,
 *                            fractional downscale, centering, bounds) and
 *                            nearest-neighbour pixel mapping.
 *   4. the player lifecycle — open_memory error paths and null safety, the
 *                            d2r_cine_next event walk (frame/audio counters,
 *                            pts, interleaving, repeatable EOF), early skip
 *                            and close/reopen determinism. The fixture is a
 *                            tiny NUT clip synthesized in memory with
 *                            FFmpeg's own MJPEG encoder + raw PCM packets,
 *                            so no game data and no downloads are involved.
 *
 * No MPQ access, no game bytes: the pattern fixtures are deterministic.
 */
#include "cine.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/frame.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0, failures = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        checks++;                                                          \
        if (!(cond)) {                                                     \
            failures++;                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);\
        }                                                                  \
    } while (0)

#define TEST_BYTES (3000)

/* deterministic 0..255 pattern */
static uint8_t pat(int i) { return (uint8_t)((i * 73 + i / 11) & 0xFF); }

static void test_memsrc_basics(void) {
    static uint8_t buf[TEST_BYTES];
    for (int i = 0; i < TEST_BYTES; i++) buf[i] = pat(i);

    CHECK(d2r_cine_memsrc_create(NULL, 10) == NULL);
    CHECK(d2r_cine_memsrc_create(buf, 0) == NULL);
    CHECK(d2r_cine_memsrc_size(NULL) == -1);

    d2r_cine_memsrc *s = d2r_cine_memsrc_create(buf, TEST_BYTES);
    CHECK(s != NULL);
    CHECK(d2r_cine_memsrc_size(s) == TEST_BYTES);

    /* bad reads */
    uint8_t out[128];
    CHECK(d2r_cine_memsrc_read(NULL, out, 16) < 0);
    CHECK(d2r_cine_memsrc_read(s, NULL, 16) < 0);
    CHECK(d2r_cine_memsrc_read(s, out, 0) < 0);
    CHECK(d2r_cine_memsrc_read(s, out, -4) < 0);

    /* sequential read in odd chunks matches the pattern */
    int total = 0;
    for (;;) {
        int n = d2r_cine_memsrc_read(s, out, 1 + (total % 37));
        CHECK(n >= 0);
        if (n == 0) break;
        for (int i = 0; i < n; i++) CHECK(out[i] == pat(total + i));
        total += n;
    }
    CHECK(total == TEST_BYTES);

    /* EOF is a repeatable 0, not an error, and never moves the cursor */
    CHECK(d2r_cine_memsrc_read(s, out, 16) == 0);
    CHECK(d2r_cine_memsrc_read(s, out, 16) == 0);

    /* SEEK_SET: 0, middle and exactly size are valid; outside is not */
    CHECK(d2r_cine_memsrc_seek(s, 0, SEEK_SET) == 0);
    CHECK(d2r_cine_memsrc_read(s, out, 8) == 8);
    for (int i = 0; i < 8; i++) CHECK(out[i] == pat(i));
    CHECK(d2r_cine_memsrc_seek(s, TEST_BYTES - 5, SEEK_SET) ==
          TEST_BYTES - 5);
    CHECK(d2r_cine_memsrc_read(s, out, 16) == 5);   /* short read at end */
    CHECK(d2r_cine_memsrc_read(s, out, 16) == 0);
    CHECK(d2r_cine_memsrc_seek(s, TEST_BYTES, SEEK_SET) == TEST_BYTES);
    CHECK(d2r_cine_memsrc_seek(s, TEST_BYTES + 1, SEEK_SET) == -1);
    CHECK(d2r_cine_memsrc_seek(s, -1, SEEK_SET) == -1);

    /* failed seeks leave the position alone */
    CHECK(d2r_cine_memsrc_seek(s, 100, SEEK_SET) == 100);
    CHECK(d2r_cine_memsrc_seek(s, TEST_BYTES + 1, SEEK_SET) == -1);
    CHECK(d2r_cine_memsrc_seek(s, 100, SEEK_CUR) == 200);

    /* SEEK_CUR in range both directions; overflow and underflow rejected */
    CHECK(d2r_cine_memsrc_seek(s, 32, SEEK_CUR) == 232);
    CHECK(d2r_cine_memsrc_seek(s, -232, SEEK_CUR) == 0);
    CHECK(d2r_cine_memsrc_seek(s, TEST_BYTES, SEEK_CUR) == TEST_BYTES);
    CHECK(d2r_cine_memsrc_seek(s, 1, SEEK_CUR) == -1);
    CHECK(d2r_cine_memsrc_seek(s, -(int64_t)TEST_BYTES - 1, SEEK_CUR) == -1);
    CHECK(d2r_cine_memsrc_seek(s, INT64_MAX, SEEK_CUR) == -1);
    CHECK(d2r_cine_memsrc_seek(s, INT64_MIN, SEEK_CUR) == -1);

    /* SEEK_END: 0 -> size; negative offset reads tail bytes; +1 rejected */
    CHECK(d2r_cine_memsrc_seek(s, 0, SEEK_END) == TEST_BYTES);
    CHECK(d2r_cine_memsrc_seek(s, -8, SEEK_END) == TEST_BYTES - 8);
    CHECK(d2r_cine_memsrc_read(s, out, 8) == 8);
    for (int i = 0; i < 8; i++) CHECK(out[i] == pat(TEST_BYTES - 8 + i));
    CHECK(d2r_cine_memsrc_seek(s, 1, SEEK_END) == -1);
    CHECK(d2r_cine_memsrc_seek(s, -(int64_t)TEST_BYTES - 1, SEEK_END) == -1);

    /* AVSEEK_SIZE — with and without a whence mixed in — returns the size
     * and never moves the cursor (FFmpeg uses it for duration probing). */
    CHECK(d2r_cine_memsrc_seek(s, 42, SEEK_SET) == 42);
    CHECK(d2r_cine_memsrc_seek(s, 0, D2R_CINE_AVISEEK_SIZE) == TEST_BYTES);
    CHECK(d2r_cine_memsrc_seek(s, 0, D2R_CINE_AVISEEK_SIZE | SEEK_END) ==
          TEST_BYTES);
    CHECK(d2r_cine_memsrc_seek(s, 0, 99) == -1);   /* unknown whence */

    d2r_cine_memsrc_free(s);
    d2r_cine_memsrc_free(NULL);
}

/* avio wrapper: real FFmpeg AVIOContext over the memsrc callbacks, with a
 * 16-byte internal buffer so refills happen constantly. Uses the same
 * d2r_cine_avio_read adapter as the player — a raw 0-at-EOF callback
 * makes FFmpeg's fill_buffer spin forever. */
static void test_avio_over_memsrc(void) {
    static uint8_t buf[TEST_BYTES];
    for (int i = 0; i < TEST_BYTES; i++) buf[i] = pat(i);

    d2r_cine_memsrc *src = d2r_cine_memsrc_create(buf, TEST_BYTES);
    CHECK(src != NULL);

    unsigned char *io = av_malloc(16);
    CHECK(io != NULL);
    AVIOContext *avio = avio_alloc_context(io, 16, 0, src,
                                           d2r_cine_avio_read, NULL,
                                           d2r_cine_memsrc_seek);
    CHECK(avio != NULL);

    uint8_t out[200];
    int total = 0;
    for (;;) {
        int n = avio_read(avio, out, sizeof out);
        if (n < 0) { CHECK(n == AVERROR_EOF); break; }
        CHECK(n > 0);
        for (int i = 0; i < n; i++) CHECK(out[i] == pat(total + i));
        total += n;
        CHECK(total <= TEST_BYTES);
    }
    CHECK(total == TEST_BYTES);

    /* read past EOF through avio keeps returning AVERROR_EOF */
    CHECK(avio_read(avio, out, 4) == AVERROR_EOF);
    CHECK(avio_read(avio, out, 4) == AVERROR_EOF);

    /* avio_size uses our AVSEEK_SIZE */
    CHECK(avio_size(avio) == TEST_BYTES);

    /* avio seeks: [0,size] ok, one past refused (avio's own accounting
     * after a refused seek is FFmpeg's business; a fresh seek resyncs) */
    CHECK(avio_seek(avio, 1000, SEEK_SET) == 1000);
    CHECK(avio_tell(avio) == 1000);
    CHECK(avio_read(avio, out, 4) == 4);
    for (int i = 0; i < 4; i++) CHECK(out[i] == pat(1000 + i));
    CHECK(avio_seek(avio, TEST_BYTES + 1, SEEK_SET) < 0);
    CHECK(avio_seek(avio, 1004, SEEK_SET) == 1004);
    CHECK(avio_seek(avio, TEST_BYTES, SEEK_SET) == TEST_BYTES);
    CHECK(avio_seek(avio, -3, SEEK_CUR) == TEST_BYTES - 3);
    /* avio_seek refuses SEEK_END itself (EINVAL) — FFmpeg demuxers use
     * avio_size() + SEEK_SET. The raw source does support SEEK_END and is
     * covered in test_memsrc_basics. */
    CHECK(avio_seek(avio, -100, SEEK_END) < 0);
    CHECK(avio_seek(avio, TEST_BYTES - 100, SEEK_SET) == TEST_BYTES - 100);
    CHECK(avio_read(avio, out, 8) == 8);
    for (int i = 0; i < 8; i++) CHECK(out[i] == pat(TEST_BYTES - 100 + i));
    CHECK(avio_seek(avio, 1, SEEK_END) < 0);

    /* avio_skip across the whole file, then a tail read */
    CHECK(avio_seek(avio, 0, SEEK_SET) == 0);
    CHECK(avio_skip(avio, TEST_BYTES - 2) == TEST_BYTES - 2);
    CHECK(avio_read(avio, out, 8) == 2);
    CHECK(out[0] == pat(TEST_BYTES - 2) && out[1] == pat(TEST_BYTES - 1));

    av_freep(&avio->buffer);
    avio_context_free(&avio);
    d2r_cine_memsrc_free(src);
}

static void test_fit(void) {
    int x, y, w, h;

    /* 640x240 logo clip in the 640x480 frame: 1x, letterboxed centered */
    d2r_cine_fit(640, 480, 640, 240, &x, &y, &w, &h);
    CHECK(x == 0 && y == 120 && w == 640 && h == 240);

    /* 640x292 act-intro clip: 1x, thicker bars */
    d2r_cine_fit(640, 480, 640, 292, &x, &y, &w, &h);
    CHECK(x == 0 && y == 94 && w == 640 && h == 292);

    /* 320x240 quarter-clip: integer 2x fills the frame */
    d2r_cine_fit(640, 480, 320, 240, &x, &y, &w, &h);
    CHECK(x == 0 && y == 0 && w == 640 && h == 480);

    /* integer floor at >= 1x: 500x250 in 640x480 fits 2x? no: min(1.28,1.92)
     * -> floor 1 -> 1x centered */
    d2r_cine_fit(640, 480, 500, 250, &x, &y, &w, &h);
    CHECK(x == 70 && y == 115 && w == 500 && h == 250);

    /* fractional downscale only below 1x */
    d2r_cine_fit(640, 480, 1280, 720, &x, &y, &w, &h);
    CHECK(x == 0 && y == 60 && w == 640 && h == 360);

    /* larger than destination in both axes */
    d2r_cine_fit(320, 240, 640, 480, &x, &y, &w, &h);
    CHECK(x == 0 && y == 0 && w == 320 && h == 240);

    /* degenerate inputs are safe */
    d2r_cine_fit(0, 480, 640, 240, &x, &y, &w, &h);
    CHECK(x == 0 && y == 0 && w == 0 && h == 0);
    d2r_cine_fit(640, 480, 0, 0, &x, &y, &w, &h);
    CHECK(x == 0 && y == 0 && w == 0 && h == 0);
    d2r_cine_fit(640, 480, -4, 240, &x, &y, &w, &h);
    CHECK(w == 0 && h == 0);
    d2r_cine_fit(640, 480, 640, 240, NULL, NULL, NULL, NULL); /* no crash */
}

static void test_blit(void) {
    /* 1x letterboxed: 4x2 source into 6x4, black 0xFF000000 bars */
    static const uint8_t src[4 * 2 * 4] = {
        /* R,G,B,A per pixel */
        1, 2, 3, 255,  4, 5, 6, 255,  7, 8, 9, 255,  10, 11, 12, 255,
        13, 14, 15, 255, 16, 17, 18, 255, 19, 20, 21, 255, 22, 23, 24, 255,
    };
    uint32_t dst[6 * 4];
    for (size_t i = 0; i < 6 * 4; i++) dst[i] = 0xFF000000u;

    d2r_cine_blit(dst, 6, 4, src, 4, 2);
    for (size_t i = 0; i < 6; i++) CHECK(dst[i] == 0xFF000000u);
    for (size_t i = 18; i < 24; i++) CHECK(dst[i] == 0xFF000000u);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 4; i++) {
            const uint8_t *p = src + (size_t)(j * 4 + i) * 4;
            uint32_t want = ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
                            ((uint32_t)p[1] << 8) | (uint32_t)p[0];
            CHECK(dst[(size_t)(1 + j) * 6 + 1 + i] == want); /* fit -> x=1 */
        }

    /* 2x integer upscale: 2x2 into 4x4, nearest mapping */
    static const uint8_t src2[2 * 2 * 4] = {
        10, 20, 30, 40, 50, 60, 70, 80,
        90, 100, 110, 120, 130, 140, 150, 160,
    };
    uint32_t d2[4 * 4];
    d2r_cine_blit(d2, 4, 4, src2, 2, 2);
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            const uint8_t *p = src2 + (size_t)((j / 2) * 2 + (i / 2)) * 4;
            uint32_t want = ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
                            ((uint32_t)p[1] << 8) | (uint32_t)p[0];
            CHECK(d2[j * 4 + i] == want);
        }

    /* degenerate calls are no-ops, not crashes */
    d2r_cine_blit(NULL, 4, 4, src2, 2, 2);
    d2r_cine_blit(d2, 4, 4, NULL, 2, 2);
    uint32_t one = 0xFF000000u;
    d2r_cine_blit(&one, 1, 1, src2, 0, 0);
    CHECK(one == 0xFF000000u);
}

/* ================================================================== *
 * 4. player lifecycle (needs a decodable stream: synthesized, no
 *    game data — FFmpeg's own MJPEG encoder + raw PCM in a NUT clip)
 * ================================================================== */

#define NV 12                 /* video frames in the fixture  */
#define FPS 12                /* fixture frame rate           */
#define W 64
#define H 48
#define RATE 8000             /* fixture audio rate, mono     */
#define SPF (RATE / FPS)      /* audio frames per video frame */

/* Deterministic yuvj420p frame; pure functions of (i+j) so decoder
 * orientation cannot change the fixture↔decode correspondence across
 * reopens. Frame-to-frame differs through luma. */
static AVFrame *mk_frame(const AVCodecContext *ec, int f) {
    AVFrame *fr = av_frame_alloc();
    if (!fr) return NULL;
    fr->format = ec->pix_fmt;
    fr->width  = ec->width;
    fr->height = ec->height;
    if (av_frame_get_buffer(fr, 0) < 0) {
        av_frame_free(&fr);
        return NULL;
    }
    for (int j = 0; j < fr->height; j++)
        for (int i = 0; i < fr->width; i++)
            fr->data[0][j * fr->linesize[0] + i] =
                (uint8_t)(i + j + 11 * f);
    for (int j = 0; j < fr->height / 2; j++)
        for (int i = 0; i < fr->width / 2; i++) {
            fr->data[1][j * fr->linesize[1] + i] =
                (uint8_t)(96 + ((i + 5 * j + 3 * f) & 31));
            fr->data[2][j * fr->linesize[2] + i] =
                (uint8_t)(160 - ((i + 7 * j + 5 * f) & 31));
        }
    fr->pts = f;
    return fr;
}

static AVPacket *raw_audio_packet(int64_t pts, int64_t dur) {
    AVPacket *p = av_packet_alloc();
    if (!p || av_new_packet(p, (size_t)SPF * 2) < 0) {
        av_packet_free(&p);
        return NULL;
    }
    int16_t *s = (int16_t *)p->data;
    for (int i = 0; i < SPF; i++)
        s[i] = (int16_t)((pts + i) * 37);
    p->stream_index = 1;
    p->pts = p->dts = pts;
    p->duration = dur;
    p->time_base = (AVRational){ 1, RATE };
    p->flags |= AV_PKT_FLAG_KEY;
    return p;
}

/* Drain encoder output until EAGAIN/EOF; 0 on success. */
static int drain_encoder(AVFormatContext *oc, AVCodecContext *ec) {
    for (;;) {
        AVPacket *p = av_packet_alloc();
        if (!p) return -1;
        int rc = avcodec_receive_packet(ec, p);
        if (rc < 0) {
            av_packet_free(&p);
            return (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) ? 0 : -1;
        }
        p->stream_index = 0;
        p->time_base = ec->time_base;
        int wr = av_interleaved_write_frame(oc, p);
        av_packet_free(&p);
        if (wr < 0) return -1;
    }
}

/* Encode NV MJPEG frames + flush; 0 on success. */
static int write_video(AVFormatContext *oc, AVCodecContext *ec) {
    for (int f = 0; f < NV; f++) {
        AVFrame *fr = mk_frame(ec, f);
        if (!fr) return -1;
        int src = avcodec_send_frame(ec, fr);
        av_frame_free(&fr);
        if (src < 0 && src != AVERROR(EAGAIN)) return -1;
        if (drain_encoder(oc, ec) < 0) return -1;
    }
    if (avcodec_send_frame(ec, NULL) < 0) return -1;
    for (;;) {
        AVPacket *p = av_packet_alloc();
        if (!p) return -1;
        int rc = avcodec_receive_packet(ec, p);
        if (rc < 0) {
            av_packet_free(&p);
            return rc == AVERROR_EOF ? 0 : -1;
        }
        p->stream_index = 0;
        p->time_base = ec->time_base;
        int wr = av_interleaved_write_frame(oc, p);
        av_packet_free(&p);
        if (wr < 0) return -1;
    }
}

/* Returns an av_malloc'd clip (free with av_free), NULL on failure. */
static uint8_t *make_clip(size_t *out_len) {
    *out_len = 0;
    AVFormatContext *oc = NULL;
    if (avformat_alloc_output_context2(&oc, NULL, "nut", NULL) < 0)
        return NULL;

    const AVCodec *venc = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
    AVCodecContext *ec = venc ? avcodec_alloc_context3(venc) : NULL;
    if (!ec) {
        avformat_free_context(oc);
        return NULL;
    }
    ec->width     = W;
    ec->height    = H;
    ec->pix_fmt   = AV_PIX_FMT_YUVJ420P;
    ec->time_base = (AVRational){ 1, FPS };
    ec->thread_count = 1;    /* deterministic encode across rounds    */
    if (avcodec_open2(ec, venc, NULL) < 0) {
        avcodec_free_context(&ec);
        avformat_free_context(oc);
        return NULL;
    }

    AVStream *vs = avformat_new_stream(oc, NULL);
    AVStream *as = avformat_new_stream(oc, NULL);
    if (!vs || !as) goto fail;
    vs->id            = 0;
    vs->time_base     = (AVRational){ 1, FPS };
    vs->avg_frame_rate = (AVRational){ FPS, 1 };
    vs->codecpar->codec_type = AVMEDIA_TYPE_VIDEO;
    vs->codecpar->codec_id   = AV_CODEC_ID_MJPEG;
    vs->codecpar->format     = AV_PIX_FMT_YUVJ420P;
    vs->codecpar->width      = W;
    vs->codecpar->height     = H;
    vs->codecpar->codec_tag  = 0;
    as->id            = 1;
    as->time_base     = (AVRational){ 1, RATE };
    as->codecpar->codec_type = AVMEDIA_TYPE_AUDIO;
    as->codecpar->codec_id   = AV_CODEC_ID_PCM_S16LE;
    as->codecpar->format     = AV_SAMPLE_FMT_S16;
    as->codecpar->sample_rate = RATE;
    av_channel_layout_default(&as->codecpar->ch_layout, 1);
    as->codecpar->codec_tag  = 0;

    if (avio_open_dyn_buf(&oc->pb) < 0) goto fail;
    if (avformat_write_header(oc, NULL) < 0) goto fail;

    if (write_video(oc, ec) < 0) goto fail;
    for (int f = 0; f < NV; f++) {
        AVPacket *ap = raw_audio_packet((int64_t)f * SPF, SPF);
        if (!ap) goto fail;
        int rc = av_interleaved_write_frame(oc, ap);
        av_packet_free(&ap);
        if (rc < 0) goto fail;
    }
    if (av_write_trailer(oc) < 0) goto fail;

    uint8_t *buf = NULL;
    long len = avio_close_dyn_buf(oc->pb, &buf);
    avcodec_free_context(&ec);
    avformat_free_context(oc);
    if (len <= 0) {
        av_free(buf);
        return NULL;
    }
    *out_len = (size_t)len;
    return buf;

fail:
    avcodec_free_context(&ec);
    if (oc) {
        if (oc->pb) {
            uint8_t *d = NULL;
            avio_close_dyn_buf(oc->pb, &d);
            av_free(d);
        }
        avformat_free_context(oc);
    }
    return NULL;
}

typedef struct {
    int      nvideos, naudios;
    uint64_t aframes;          /* audio frames total                  */
    double   first_pts, last_pts;
    uint8_t *first_rgba;       /* caller-provided W*H*4 sink or NULL  */
} walk_t;

/* Drain one open player; event-level sanity CHECKs happen here.
 * Returns 0 on a clean EOF walk, -1 on decode error. */
static int walk(d2r_cine *c, walk_t *w) {
    uint8_t *first_rgba = w->first_rgba;   /* survive the zeroing below */
    memset(w, 0, sizeof *w);
    w->first_rgba = first_rgba;
    int kind, n;
    const uint8_t *rgba;
    const int16_t *sm;
    double pts;
    int rc;

    while ((rc = d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n)) !=
           D2R_CINE_EOF) {
        if (rc == D2R_CINE_ERROR) {
            fprintf(stderr, "walk: decode error: %s\n",
                    d2r_cine_errstr(c));
            return -1;
        }
        CHECK(rc == kind);
        if (kind == D2R_CINE_VIDEO) {
            CHECK(rgba != NULL);
            w->nvideos++;
            CHECK(d2r_cine_frames(c) == w->nvideos);
            if (w->nvideos == 1) {
                w->first_pts = pts;
                CHECK(pts == 0.0);
                if (w->first_rgba) {
                    memcpy(w->first_rgba, rgba, (size_t)W * H * 4);
                }
            } else {
                CHECK(pts > w->last_pts);      /* strictly increasing */
            }
            w->last_pts = pts;
        } else if (kind == D2R_CINE_AUDIO) {
            CHECK(sm != NULL);
            CHECK(n > 0);
            w->naudios++;
            w->aframes += (uint64_t)n;
        }
    }
    return 0;
}

static void test_lifecycle(void) {
    size_t len = 0;
    uint8_t *bytes = make_clip(&len);
    CHECK(bytes != NULL);
    CHECK(len > 0);
    if (!bytes) return;

    /* ---- null / error paths of open_memory ---- */
    d2r_cine *c = NULL;
    char err[256];
    CHECK(d2r_cine_open_memory(NULL, bytes, len, err, sizeof err) == -1);
    CHECK(d2r_cine_open_memory(&c, NULL, len, err, sizeof err) == -1 &&
          c == NULL);
    CHECK(d2r_cine_open_memory(&c, bytes, 0, err, sizeof err) == -1);
    static const uint8_t junk[3000] = "this is not a media file at all";
    CHECK(d2r_cine_open_memory(&c, junk, sizeof junk, err,
                               sizeof err) == -1);
    CHECK(c == NULL);
    CHECK(err[0] != '\0');
    CHECK(d2r_cine_open_memory(&c, junk, sizeof junk, NULL, 0) == -1);
    CHECK(d2r_cine_frames(NULL) == 0);
    CHECK(d2r_cine_skip_requested(NULL) == 0);
    CHECK(d2r_cine_errstr(NULL)[0] != '\0');
    d2r_cine_close(NULL);                      /* no crash */

    /* ---- open #1: info + full walk ---- */
    CHECK(d2r_cine_open_memory(&c, bytes, len, err, sizeof err) == 0);
    CHECK(c != NULL);
    d2r_cine_info in;
    CHECK(d2r_cine_get_info(c, &in) == 0);
    CHECK(in.w == W && in.h == H);
    CHECK(in.fps == (double)FPS);
    CHECK(in.duration > 0.0);
    CHECK(in.has_audio == 1);
    CHECK(in.sample_rate == RATE);
    CHECK(in.channels == 1);
    CHECK(in.bytes == (uint64_t)len);
    CHECK(strcmp(in.vcodec, "mjpeg") == 0);
    CHECK(strcmp(in.acodec, "pcm_s16le") == 0);
    CHECK(d2r_cine_frames(c) == 0);
    CHECK(d2r_cine_skip_requested(c) == 0);

    walk_t w1;
    w1.first_rgba = malloc((size_t)W * H * 4);
    CHECK(w1.first_rgba != NULL);
    CHECK(walk(c, &w1) == 0);
    CHECK(w1.nvideos == NV);                   /* frame counter exact  */
    CHECK(d2r_cine_frames(c) == NV);
    CHECK(w1.naudios > 0);                     /* interleaved audio    */
    CHECK(w1.aframes > 0);
    /* resampled 8000 -> 44100 mono->stereo: ~5.5125x, small filter slack */
    uint64_t want_a = (uint64_t)NV * SPF * D2R_CINE_AUDIO_RATE / RATE;
    CHECK(w1.aframes + 64 >= want_a &&
          w1.aframes <= want_a + 64 + want_a / 1000);
    CHECK(w1.last_pts > 0.0);
    /* frame 0 content actually varies within the frame (pattern present) */
    CHECK(w1.first_rgba[0] != w1.first_rgba[(size_t)W * 4]);

    /* EOF repeats; counters frozen */
    int kind, n;
    const uint8_t *rgba;
    const int16_t *sm;
    double pts;
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_EOF);
    CHECK(kind == D2R_CINE_EOF && n == 0 && rgba == NULL && sm == NULL);
    CHECK(d2r_cine_frames(c) == NV);
    d2r_cine_close(c);

    /* ---- close/reopen: same frozen bytes, identical results ---- */
    for (int round = 0; round < 3; round++) {
        CHECK(d2r_cine_open_memory(&c, bytes, len, err, sizeof err) == 0);
        d2r_cine_info rin;
        CHECK(d2r_cine_get_info(c, &rin) == 0);
        CHECK(rin.w == in.w && rin.h == in.h && rin.fps == in.fps &&
              rin.duration == in.duration && rin.has_audio == in.has_audio &&
              rin.sample_rate == in.sample_rate &&
              rin.channels == in.channels && rin.bytes == in.bytes &&
              strcmp(rin.vcodec, in.vcodec) == 0 &&
              strcmp(rin.acodec, in.acodec) == 0);
        walk_t w2;
        w2.first_rgba = malloc((size_t)W * H * 4);
        CHECK(w2.first_rgba != NULL);
        CHECK(walk(c, &w2) == 0);
        CHECK(w2.nvideos == w1.nvideos);
        CHECK(w2.naudios == w1.naudios);
        CHECK(w2.aframes == w1.aframes);
        CHECK(w2.first_pts == w1.first_pts && w2.last_pts == w1.last_pts);
        CHECK(memcmp(w2.first_rgba, w1.first_rgba,
                     (size_t)W * H * 4) == 0);
        free(w2.first_rgba);
        d2r_cine_close(c);
    }

    /* ---- skip: counters stop early; skip is idempotent ---- */
    CHECK(d2r_cine_open_memory(&c, bytes, len, err, sizeof err) == 0);
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_VIDEO);
    d2r_cine_request_skip(c);
    CHECK(d2r_cine_skip_requested(c) == 1);
    d2r_cine_request_skip(c);                  /* idempotent */
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_EOF);
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_EOF);
    CHECK(d2r_cine_frames(c) == 1);
    d2r_cine_close(c);

    /* skip before the first next(): immediate EOF, zero frames */
    CHECK(d2r_cine_open_memory(&c, bytes, len, err, sizeof err) == 0);
    d2r_cine_request_skip(c);
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_EOF);
    CHECK(d2r_cine_frames(c) == 0);
    d2r_cine_close(c);

    free(w1.first_rgba);
    av_free(bytes);
}

int main(void) {
    /* the synthetic MJPEG fixture intentionally uses the (deprecated)
     * full-range yuvj420p; silence FFmpeg's warning-level chatter but
     * keep real errors visible. */
    av_log_set_level(AV_LOG_ERROR);
    test_memsrc_basics();
    test_avio_over_memsrc();
    test_fit();
    test_blit();
    test_lifecycle();
    printf("cine_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
