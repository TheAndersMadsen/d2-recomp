/* Authored structural regression retained from wave 28. No malformed payload
 * enters FFmpeg. Optional real lane performs one bounded clock traversal. */
#define main lifecycle_regression_main
#include "../astra_wave23/bink_lifecycle_test.c"
#undef main
#include "../../platform/host/cine_ffmpeg.c"
#include <libavutil/log.h>
#include <stdarg.h>

static void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (i * 8));
}
static size_t envelope(uint8_t *p, unsigned tracks) {
    size_t first = 44 + 12 * tracks + 16, size = first + 24;
    memset(p, 0, size);
    memcpy(p, "BIKi", 4);
    const uint32_t words[] = {(uint32_t)size - 8, 3, 8, 3, 320, 200, 12, 1, 0, tracks};
    for (unsigned i = 0; i < 10; ++i) put32(p + 4 + 4 * i, words[i]);
    for (unsigned i = 0; i < 4; ++i)
        put32(p + 44 + 12 * tracks + 4 * i, (uint32_t)first + 8 * i + 1);
    return size;
}
static void unknown(d2r_cine_bink_metadata m) {
    assert(!m.valid && !m.total_frames && m.header_dimension_mode == UINT32_MAX);
}
static void structural(void) {
    uint8_t p[4096], q[4096];
    size_t len = envelope(p, 1);
    for (size_t n = 0; n < len; ++n) unknown(cine_bink_metadata(p, n));
    unknown(cine_bink_metadata(NULL, 44));
    for (unsigned t = 0; t <= 256; t = t == 0 ? 1 : t * 2) {
        len = envelope(p, t);
        for (char v = 'f'; v <= 'i'; ++v) {
            p[3] = (uint8_t)v;
            d2r_cine_bink_metadata m = cine_bink_metadata(p, len);
            assert(m.valid == 3 && m.total_frames == 3 && !m.header_dimension_mode);
        }
    }
    len = envelope(p, 0);
    const char *bad[] = {"BIKb", "BIKj", "BIKk", "KB2i", "SMK2", "SMUS", "junk"};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
        memcpy(q, p, len); memcpy(q, bad[i], 4); unknown(cine_bink_metadata(q, len));
    }
    const uint32_t changes[][2] = {
        {8,0}, {8,1000001}, {8,0x40000000}, {8,UINT32_MAX},
        {16,2}, {16,UINT32_MAX}, {4,0}, {4,35}, {4,64*1024*1024},
        {4,0xfffffff8}, {4,UINT32_MAX}, {20,0}, {24,0x80000000},
        {28,0}, {32,0}, {40,257}, {40,UINT32_MAX}, {12,0}, {12,9999},
        {44,44}, {56,78}, {56,82}, {48,60}, {48,58}, {48,82}, {12,7}
    };
    for (unsigned i = 0; i < sizeof changes / sizeof *changes; ++i) {
        memcpy(q, p, len); put32(q + changes[i][0], changes[i][1]);
        unknown(cine_bink_metadata(q, len));
    }
    memcpy(q, p, len); put32(q + 4, 48); unknown(cine_bink_metadata(q, 56));
    memcpy(q, "ARCHIVE", 7); memcpy(q + 7, p, len);
    unknown(cine_bink_metadata(q, len + 7));
    assert(cine_bink_metadata(q + 7, len).valid == 3);
    memset(p + len, 0x5a, 16); assert(cine_bink_metadata(p, len + 16).valid == 3);
    for (unsigned mode_code = 0; mode_code < 8; ++mode_code) {
        put32(p + 36, (mode_code << 28) | 0x80120000);
        d2r_cine_bink_metadata m = cine_bink_metadata(p, len);
        assert(m.total_frames == 3);
        assert(m.valid == (mode_code < 6 ? 3u : 1u));
        assert(m.header_dimension_mode == (mode_code < 6 ? mode_code << 28 : UINT32_MAX));
    }
    put32(p + 36, 0x40000000); put32(p + 20, 0x40000000);
    d2r_cine_bink_metadata m = cine_bink_metadata(p, len);
    assert(m.valid == 1 && m.total_frames == 3 && m.header_dimension_mode == UINT32_MAX);
    /* Agreement gates and cached query, using authored decoder identity only. */
    len = envelope(p, 0);
    d2r_cine_memsrc src = {p, (int64_t)len, 0};
    AVInputFormat format = {.name = "bink"};
    AVFormatContext fmt = {.iformat = &format};
    AVCodecContext vc = {.codec_id = AV_CODEC_ID_BINKVIDEO,
                         .codec_tag = 0x694b4942, .width = 320, .height = 200};
    d2r_cine c = {.src = &src, .fmt = &fmt, .vctx = &vc};
    cine_cache_bink_metadata(&c);
    assert(!d2r_cine_get_bink_metadata(&c, &m) && m.valid == 3);
    assert(d2r_cine_get_bink_metadata(NULL, &m) == -1); unknown(m);
    assert(d2r_cine_get_bink_metadata(&c, NULL) == -1);
    for (unsigned i = 0; i < 5; ++i) {
        if (i == 0) vc.width++;
        if (i == 1) { vc.width--; vc.height++; }
        if (i == 2) { vc.height--; vc.codec_tag++; }
        if (i == 3) { vc.codec_tag--; vc.codec_id = AV_CODEC_ID_SMACKVIDEO; }
        if (i == 4) { vc.codec_id = AV_CODEC_ID_BINKVIDEO; format.name = "smk"; }
        cine_cache_bink_metadata(&c);
        assert(d2r_cine_get_bink_metadata(&c, &m) == -1); unknown(m);
    }
    puts("metadata structural/query: PASS (truncation, versions, extent/index/count, modes, agreement, unknown reset)");
}

static unsigned ffmpeg_errors;
static void logger(void *ctx, int level, const char *fmt, va_list args) {
    (void)ctx;
    if (level <= AV_LOG_ERROR) { ++ffmpeg_errors; vfprintf(stderr, fmt, args); }
}
#include <math.h>

static void rate_cases(void) {
    uint8_t p[4096]; size_t len = envelope(p, 0);
    d2r_cine_memsrc src = {p, (int64_t)len, 0};
    AVInputFormat format = {.name = "bink"};
    AVStream stream = {.time_base = {1001, 30000}, .duration = 3};
    AVStream *streams[] = {&stream};
    AVFormatContext fmt = {.iformat = &format, .nb_streams = 1, .streams = streams};
    AVCodecContext vc = {.codec_id = AV_CODEC_ID_BINKVIDEO,
                         .codec_tag = 0x694b4942, .width = 320, .height = 200};
    d2r_cine c = {.src = &src, .fmt = &fmt, .vctx = &vc};
    d2r_cine_bink_metadata m;
    const uint32_t pairs[][4] = {
        {30000,1001,1001,30000}, {60000,2002,1001,30000},
        {UINT32_MAX,UINT32_MAX,1,1}, {INT32_MAX,1,1,INT32_MAX},
        {1,INT32_MAX,INT32_MAX,1}, {UINT32_MAX-1,2,1,INT32_MAX}
    };
    for (char v = 'f'; v <= 'i'; ++v) {
        p[3] = (uint8_t)v; vc.codec_tag = cine_le32(p);
        for (unsigned i = 0; i < sizeof pairs / sizeof *pairs; ++i) {
            put32(p + 28, pairs[i][0]); put32(p + 32, pairs[i][1]);
            stream.time_base = (AVRational){(int)pairs[i][2], (int)pairs[i][3]};
            cine_cache_bink_metadata(&c);
            assert(!d2r_cine_get_bink_metadata(&c, &m) && m.valid == 7);
            assert(m.rate_num == pairs[i][0] && m.rate_den == pairs[i][1]);
        }
    }
    put32(p + 28, 30000); put32(p + 32, 1001);
    for (unsigned mode = 0; mode < 8; ++mode) {
        put32(p + 36, mode << 28);
        stream.time_base = (AVRational){1001,30000};
        cine_cache_bink_metadata(&c);
        assert(!d2r_cine_get_bink_metadata(&c, &m));
        assert(m.valid == (mode < 6 ? 7u : 5u));
        assert(m.header_dimension_mode == (mode < 6 ? mode << 28 : UINT32_MAX));
    }
    put32(p + 36, 0);
    for (unsigned i = 0; i < 10; ++i) {
        stream.time_base = (AVRational){1001,30000}; stream.duration = 3;
        c.vs = 0; fmt.nb_streams = 1; fmt.streams = streams; streams[0] = &stream;
        put32(p + 28, 30000); put32(p + 32, 1001);
        if (i == 0) stream.time_base.num = 0;
        if (i == 1) stream.time_base.den = -1;
        if (i == 2) stream.time_base.den = 29999;
        if (i == 3) stream.duration = AV_NOPTS_VALUE;
        if (i == 4) stream.duration = 4;
        if (i == 5) c.vs = -1;
        if (i == 6) c.vs = 1;
        if (i == 7) fmt.streams = NULL;
        if (i == 8) streams[0] = NULL;
        /* Not exactly representable as signed AVRational; no wrap/rounding. */
        if (i == 9) { put32(p + 28, UINT32_MAX); put32(p + 32, 1);
                     stream.time_base = (AVRational){1,INT32_MAX}; }
        cine_cache_bink_metadata(&c);
        assert(!d2r_cine_get_bink_metadata(&c, &m) && m.valid == 3);
        assert(!m.rate_num && !m.rate_den && m.total_frames == 3);
    }
    for (unsigned i = 0; i < 5; ++i) {
        len = envelope(p, 0); src.size = (int64_t)len;
        if (i == 0) put32(p + 28, 0);
        if (i == 1) put32(p + 32, 0);
        if (i == 2) p[3] = 'k';
        if (i == 3) src.size = 32;
        if (i == 4) put32(p + 4, UINT32_MAX);
        memset(&c.bink_metadata, 0xa5, sizeof c.bink_metadata);
        cine_cache_bink_metadata(&c);
        assert(d2r_cine_get_bink_metadata(&c, &m) == -1);
        unknown(m); assert(!m.rate_num && !m.rate_den);
    }
    memset(&m, 0xa5, sizeof m);
    assert(d2r_cine_get_bink_metadata(NULL, &m) == -1);
    unknown(m); assert(!m.rate_num && !m.rate_den);
    puts("rate: PASS (exact/reduced/raw limits, modes, clock disagreement, zero, overflow, unsupported, truncated, reset)");
}

static void real_clock(const char *path) {
    FILE *f = fopen(path, "rb"); assert(f);
    assert(!fseek(f, 0, SEEK_END)); long size = ftell(f); assert(size > 0);
    rewind(f); uint8_t *p = malloc((size_t)size); assert(p);
    assert(fread(p, 1, (size_t)size, f) == (size_t)size); assert(!fclose(f));
    d2r_cine *c = NULL; char err[256];
    av_log_set_callback(logger);
    assert(!d2r_cine_open_memory(&c, p, (size_t)size, err, sizeof err));
    d2r_cine_bink_metadata m, after; d2r_cine_info info;
    assert(!d2r_cine_get_bink_metadata(c, &m) && m.valid == 7);
    assert(m.rate_num == cine_le32(p + 28) && m.rate_den == cine_le32(p + 32));
    assert(!d2r_cine_get_info(c, &info));
    double step = (double)m.rate_den / m.rate_num;
    assert(fabs(info.duration - m.total_frames * step) <= 1e-6);
    unsigned video = 0, audio = 0; int rc = -1;
    for (unsigned event = 0; event < 4096; ++event) {
        int kind, n; const uint8_t *rgba; const int16_t *pcm; double pts;
        rc = d2r_cine_next(c, &kind, &rgba, &pts, &pcm, &n);
        assert(rc == kind);
        if (rc == D2R_CINE_VIDEO) {
            assert(rgba && fabs(pts - video * step) < 1e-9); ++video;
        } else if (rc == D2R_CINE_AUDIO) ++audio;
        else break;
    }
    assert(rc == D2R_CINE_EOF && video == m.total_frames && !ffmpeg_errors);
    assert(!d2r_cine_get_bink_metadata(c, &after));
    assert(after.valid == m.valid && after.rate_num == m.rate_num &&
           after.rate_den == m.rate_den && after.total_frames == m.total_frames);
    printf("real clock: rate=%u/%u video=%u audio=%u duration=%.9f last_pts=%.9f EOF=true errors=0 PASS\n",
           m.rate_num, m.rate_den, video, audio, info.duration, (video-1)*step);
    d2r_cine_close(c); free(p);
}
int main(int argc, char **argv) {
    assert(argc == 1 || argc == 2);
    structural(); assert(!lifecycle_regression_main()); rate_cases();
    if (argc == 2) real_clock(argv[1]);
    else puts("real clock: SKIP (no private sample supplied)");
    return 0;
}
