/* White-box structural tests intentionally include the decoder implementation:
 * malformed authored envelopes never enter FFmpeg. Do not also link cine_ffmpeg.c.
 * The optional private lane uses actual open/query/decode and unchanged binding.
 * Reuse the prior lifecycle fixture for its shim captures and regression gates. */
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

static unsigned real_opens, real_closes, ffmpeg_errors;
static d2r_cine *real_session;
static const uint8_t *retained;
static size_t retained_len;
static unsigned retained_sum;
static unsigned checksum(const uint8_t *p, size_t n) {
    unsigned h = 0;
    for (size_t i = 0; i < n; ++i) h = h * 33u + p[i];
    return h;
}
static void logger(void *ctx, int level, const char *fmt, va_list args) {
    (void)ctx;
    if (level <= AV_LOG_ERROR) { ++ffmpeg_errors; vfprintf(stderr, fmt, args); }
}
static int real_open(void *ctx, const uint8_t *bytes, size_t length,
                     void **out, d2r_cine_binding_info *info) {
    (void)ctx;
    d2r_cine *c = NULL; char err[256];
    assert(!d2r_cine_open_memory(&c, bytes, length, err, sizeof err));
    *out = c; real_session = c; ++real_opens;
    retained = bytes; retained_len = length; retained_sum = checksum(bytes, length);
    d2r_cine_info ci; d2r_cine_bink_metadata m;
    assert(!d2r_cine_get_info(c, &ci));
    assert(!d2r_cine_get_bink_metadata(c, &m));
    const uint32_t both = D2R_CINE_BINK_EXACT_TOTAL_FRAMES | D2R_CINE_BINK_HEADER_MODE_VERIFIED;
    if ((m.valid & both) != both || m.header_dimension_mode ||
        ci.w <= 0 || ci.h <= 0 || !m.total_frames || m.total_frames > INT32_MAX)
        return -1;
    *info = (d2r_cine_binding_info){(uint32_t)ci.w, (uint32_t)ci.h,
                                  m.total_frames, m.header_dimension_mode};
    assert(ci.w == 640 && ci.h == 240 && m.total_frames == 184);
    assert(d2r_cine_frames(c) == 0);
    return 0;
}
static void complete_decode(d2r_cine *c) {
    d2r_cine_bink_metadata m;
    assert(!d2r_cine_get_bink_metadata(c, &m));
    unsigned video = 0, audio = 0; int rc = -1;
    for (unsigned events = 0; events < 4096; ++events) {
        int kind, n; double pts; const uint8_t *rgba; const int16_t *pcm;
        rc = d2r_cine_next(c, &kind, &rgba, &pts, &pcm, &n);
        assert(rc == kind);
        if (rc == D2R_CINE_VIDEO) { assert(rgba); ++video; }
        else if (rc == D2R_CINE_AUDIO) ++audio;
        else break;
    }
    assert(rc == D2R_CINE_EOF && video == m.total_frames && !ffmpeg_errors);
    assert(d2r_cine_frames(c) == (int)video && !d2r_cine_skip_requested(c));
    assert(!d2r_cine_get_bink_metadata(c, &m) && m.total_frames == video);
    printf("real decode: advertised=%u video=%u audio=%u EOF=true errors=%u PASS\n",
           m.total_frames, video, audio, ffmpeg_errors);
}
static void real_close(void *ctx, void *decoder) {
    (void)ctx;
    assert(retained && retained_sum == checksum(retained, retained_len));
    d2r_cine_close(decoder); ++real_closes; retained = NULL;
}
static void private_guest(const char *dir) {
    av_log_set_callback(logger);
    d2r_file_set_root(dir);
    uint32_t h = d2r_CreateFileA("archive.bik", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    assert(h != D2R_INVALID_HANDLE);
    assert(d2r_SetFilePointer(h, 7, NULL, D2R_FILE_BEGIN) == 7);
    d2r_memory *mem = d2r_mem_reserve(); assert(mem);
    d2r_cine_binding_backend be = {NULL, real_open, real_close};
    d2r_cine_binding *b = d2r_cine_binding_create(mem, 0x40000000, 2, 64*1024*1024, &be);
    assert(b);
    d2r_bink_lifecycle cb = d2r_cine_binding_callbacks(b);
    uint32_t obj = cb.open(cb.context, mem, h, 0x00800000);
    assert(obj == 0x40000000 && real_opens == 1 && !real_closes);
    assert(d2r_load32(mem, obj, 0) == 640 && d2r_load32(mem, obj + 4, 0) == 240);
    assert(d2r_load32(mem, obj + 8, 0) == 184 && d2r_load32(mem, obj + 12, 0) == 1);
    assert(d2r_GetFileType(h) == 1);
    assert(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT) == retained_len + 7);
    assert(d2r_CloseHandle(h));
    uint32_t replacement = d2r_CreateFileA("archive.bik", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    assert(replacement != D2R_INVALID_HANDLE);
    complete_decode(real_session);
    cb.close(cb.context, mem, obj); cb.close(cb.context, mem, obj);
    assert(real_closes == 1 && !d2r_mem_is_mapped(mem, obj, 16));
    assert(d2r_GetFileType(replacement) == 1);
    assert(d2r_SetFilePointer(replacement, 0, NULL, D2R_FILE_CURRENT) == 0);
    assert(d2r_CloseHandle(replacement));
    assert(!d2r_cine_binding_destroy(b) && real_closes == 1);
    assert(!d2r_mem_destroy(mem)); d2r_registry_reset();
    puts("real guest: prefix=640/240/184/1 origin=7 borrowed ownership, immutable copy, single cleanup PASS");
}
int main(int argc, char **argv) {
    assert(argc == 1 || argc == 2);
    structural();
    assert(!lifecycle_regression_main());
    if (argc == 2) private_guest(argv[1]);
    else puts("private real media: SKIP (supply directory containing ARCHIVE + sample as archive.bik)");
    return 0;
}
