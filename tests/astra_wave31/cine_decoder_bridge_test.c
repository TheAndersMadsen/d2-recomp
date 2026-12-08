/* Default: authored decoder boundary failures, no FFmpeg dependency.
 * -DD2R_CINE_BRIDGE_REAL: link actual cine_ffmpeg.c; pass movie path only.
 * Both lanes use the production bridge, session, copy and arena. */
#include "cine_decoder_bridge.h"
#include "cine.h"
#include "cine_binding.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(x) do { ++checks; assert(x); } while (0)

#ifndef D2R_CINE_BRIDGE_REAL
struct d2r_cine { unsigned calls, videos; uint8_t rgba[8]; };
static unsigned fault, opens, closes, calls;
static d2r_cine *live;
int d2r_cine_open_memory(d2r_cine **out, const uint8_t *p, size_t n,
                         char *error, size_t size)
{
    (void)p; (void)n;
    ++opens; *out = live = calloc(1, sizeof(**out)); CHECK(live != NULL);
    if (fault == 1) { snprintf(error, size, "authored partial open"); return -1; }
    return 0;
}
void d2r_cine_close(d2r_cine *c)
{ if (c) { ++closes; CHECK(c == live); free(c); live = NULL; } }
int d2r_cine_get_info(const d2r_cine *c, d2r_cine_info *out)
{
    *out = (d2r_cine_info){0}; out->w = 2; out->h = 1;
    out->fps = 987.654; /* Must not leak into exact rational metadata. */
    if (fault == 2) return -1;
    if (fault == 5) out->w = out->h = INT32_MAX;
    if (fault == 6) out->h = 0;
    if (fault == 14 && c->videos) out->w = 3;
    return 0;
}
int d2r_cine_get_bink_metadata(const d2r_cine *c, d2r_cine_bink_metadata *out)
{
    (void)c; *out = (d2r_cine_bink_metadata){0};
    out->valid = 7; out->rate_num = 30000; out->rate_den = 1001;
    out->total_frames = 2; out->header_dimension_mode = 0;
    if (fault == 3) out->valid = 1;
    if (fault == 4) out->header_dimension_mode = 0x10000000;
    if (fault == 7) out->total_frames = 0;
    if (fault == 15) return -1; /* Even populated output on error is rejected. */
    if (fault == 16) out->valid &= ~D2R_CINE_BINK_EXACT_RATE;
    if (fault == 17) out->rate_num = 0;
    if (fault == 18) out->rate_den = 0;
    if (fault == 19) out->rate_num = out->rate_den = UINT32_MAX;
    if (fault == 20) { out->rate_num = UINT32_MAX; out->rate_den = UINT32_MAX - 1; }
    return 0;
}
const char *d2r_cine_errstr(const d2r_cine *c)
{ (void)c; return "authored decoder error"; }
int d2r_cine_next(d2r_cine *c, int *kind, const uint8_t **rgba,
                   double *pts, const int16_t **pcm, int *n)
{
    ++calls; ++c->calls; *pts = 0; *pcm = NULL; *n = 0; *rgba = NULL;
    if (fault == 8) return D2R_CINE_EOF;
    if (fault == 9) return D2R_CINE_ERROR; /* kind deliberately untouched */
    if (fault == 11) return *kind = D2R_CINE_AUDIO;
    if (fault == 12) return *kind = 99;
    if (c->calls % 2 == 1) return *kind = D2R_CINE_AUDIO;
    if (c->videos >= 2 && fault != 10) return D2R_CINE_EOF;
    ++c->videos;
    const uint8_t pixels[] = {(uint8_t)c->videos, 37, 211, 255, 90, 12, 33, 77};
    memcpy(c->rgba, pixels, sizeof pixels);
    if (fault != 13) *rgba = c->rgba;
    return *kind = D2R_CINE_VIDEO;
}
static d2r_cine_decoder_bridge *open_authored(void)
{
    d2r_cine_decoder_bridge *b = NULL;
    static const uint8_t input[] = {1}; char error[256];
    CHECK(d2r_cine_decoder_bridge_open(&b, input, sizeof input, 0, 0,
        error, sizeof error) == D2R_CINE_BRIDGE_OK);
    CHECK(b != NULL && !error[0]); return b;
}
#else
static unsigned reference_audio;
static const uint8_t *reference_frame(d2r_cine *c)
{
    for (unsigned i = 0; i < 4096; ++i) {
        int kind, n; const uint8_t *rgba; const int16_t *pcm; double pts;
        int rc = d2r_cine_next(c, &kind, &rgba, &pts, &pcm, &n);
        CHECK(rc == D2R_CINE_VIDEO || rc == D2R_CINE_AUDIO);
        if (rc == D2R_CINE_VIDEO) return rgba;
        ++reference_audio;
    }
    CHECK(0); return NULL;
}
#endif

/* Each channel checked against decoder RGBA, every output alpha/pad byte zero;
 * destination includes row padding and an outer border that must survive. */
static void check_copy(d2r_cine_frame_session *s, const d2r_cine_copy_frame *f,
                        d2r_memory *mem, uint32_t mapped, const uint8_t *rgba)
{
    uint32_t pitch = (f->width + 2) * 4 + 12, height = f->height + 2;
    d2r_cine_copy_destination dst = {0x10000, pitch * height, f->width + 2, height, (int32_t)pitch};
    uint8_t *p = d2r_mem_host_ptr(mem, dst.address, mapped);
    CHECK(p != NULL);
    for (unsigned order = 0; order < 2; ++order) {
        memset(p, 0xa5, mapped);
        CHECK(d2r_cine_frame_session_copy(s, mem, &dst, 1, 1, 0,
            2 | (order ? 0x10000 : 0), 0) == D2R_CINE_COPY_OK);
        for (uint32_t y = 0; y < height; ++y) {
            for (uint32_t x = 0; x < pitch; ++x) {
                uint8_t want = 0xa5;
                if (y >= 1 && y <= f->height && x >= 4 && x < 4 + f->width * 4) {
                    unsigned channel = (x - 4) % 4;
                    size_t offset = ((size_t)(y - 1) * f->width + (x - 4) / 4) * 4;
                    want = channel == 3 ? 0 : rgba[offset + (order ? channel : 2 - channel)];
                }
                CHECK(p[(size_t)y * pitch + x] == want);
            }
        }
        for (uint32_t i = dst.capacity; i < mapped; ++i) CHECK(p[i] == 0xa5);
    }
    memset(p, 0xa5, mapped);
    CHECK(d2r_cine_frame_session_copy(s, mem, &dst, 1, 1, 0, 3, 0) == D2R_CINE_COPY_UNSUPPORTED);
    for (uint32_t i = 0; i < mapped; ++i) CHECK(p[i] == 0xa5);
}

int main(int argc, char **argv)
{
    d2r_cine_decoder_bridge *b;
    d2r_cine_session_metadata m;
#ifndef D2R_CINE_BRIDGE_REAL
    (void)argc; (void)argv;
    uint8_t byte = 1; char error[256];
    b = (void *)1;
    CHECK(d2r_cine_decoder_bridge_open(&b, &byte, 1, 0, 1, error, sizeof error) == D2R_CINE_BRIDGE_INVALID && !b);
    CHECK(d2r_cine_decoder_bridge_open(&b, &byte, 1, 1, 0, NULL, 0) == D2R_CINE_BRIDGE_INVALID && !b);
    CHECK(d2r_cine_decoder_bridge_open(&b, NULL, 1, 1, 1, NULL, 0) == D2R_CINE_BRIDGE_INVALID);
    CHECK(d2r_cine_decoder_bridge_open(&b, &byte, (size_t)D2R_CINE_COPY_LIMIT + 1, 1, 1, NULL, 0) == D2R_CINE_BRIDGE_UNSUPPORTED);
    CHECK(!opens && !closes);
    for (fault = 1; fault <= 7; ++fault) {
        CHECK(d2r_cine_decoder_bridge_open(&b, &byte, 1, 1, 1, error, sizeof error) ==
            (fault == 1 ? D2R_CINE_BRIDGE_DECODE_ERROR : D2R_CINE_BRIDGE_UNSUPPORTED));
        CHECK(!b && error[0] && opens == closes && !live);
    }
    for (fault = 15; fault <= 18; ++fault) {
        for (unsigned explicit_rate = 0; explicit_rate < 2; ++explicit_rate) {
            CHECK(d2r_cine_decoder_bridge_open(&b, &byte, 1,
                explicit_rate ? 30000 : 0, explicit_rate ? 1001 : 0,
                error, sizeof error) == D2R_CINE_BRIDGE_UNSUPPORTED);
            CHECK(!b && error[0] && opens == closes && !live && !calls);
        }
    }
    fault = 0;
    CHECK(d2r_cine_decoder_bridge_open(&b, &byte, 1, 30, 1,
        error, sizeof error) == D2R_CINE_BRIDGE_INVALID);
    CHECK(!b && error[0] && opens == closes && !calls);
    const uint32_t rates[][3] = {{0,30000,1001}, {0,60000,2002},
        {19,1,1}, {19,UINT32_MAX,UINT32_MAX}, {20,UINT32_MAX,UINT32_MAX-1}};
    for (unsigned i = 0; i < sizeof rates / sizeof rates[0]; ++i) {
        fault = rates[i][0];
        CHECK(d2r_cine_decoder_bridge_open(&b, &byte, 1, rates[i][1], rates[i][2],
            error, sizeof error) == D2R_CINE_BRIDGE_OK);
        CHECK(!d2r_cine_decoder_bridge_metadata(b, &m));
        CHECK(m.rate_num == (fault ? UINT32_MAX : 30000));
        CHECK(m.rate_den == (fault == 20 ? UINT32_MAX-1 : fault ? UINT32_MAX : 1001));
        CHECK(!calls && !error[0]);
        d2r_cine_decoder_bridge_close(b);
        CHECK(opens == closes && !live);
    }
    fault = 20;
    CHECK(d2r_cine_decoder_bridge_open(&b, &byte, 1, UINT32_MAX-1, UINT32_MAX,
        error, sizeof error) == D2R_CINE_BRIDGE_INVALID);
    CHECK(!b && opens == closes && !calls);
    fault = 0; b = open_authored();
#else
    CHECK(argc == 2);
    FILE *fp = fopen(argv[1], "rb"); CHECK(fp != NULL);
    CHECK(!fseek(fp, 0, SEEK_END)); long length = ftell(fp);
    CHECK(length > 0 && length <= D2R_CINE_COPY_LIMIT); rewind(fp);
    uint8_t *bytes = malloc((size_t)length); CHECK(bytes != NULL);
    CHECK(fread(bytes, 1, (size_t)length, fp) == (size_t)length); CHECK(!fclose(fp));
    char error[256]; d2r_cine *reference = NULL;
    CHECK(!d2r_cine_open_memory(&reference, bytes, (size_t)length, error, sizeof error));
    CHECK(d2r_cine_decoder_bridge_open(&b, bytes, (size_t)length,
        0, 0, error, sizeof error) == D2R_CINE_BRIDGE_OK);
#endif
    CHECK(!d2r_cine_decoder_bridge_metadata(b, &m));
    CHECK(m.known == 7 && !m.dimension_mode && m.total_frames <= 256);
#ifdef D2R_CINE_BRIDGE_REAL
    d2r_cine_bink_metadata real_metadata;
    d2r_cine_info info;
    CHECK(!d2r_cine_get_bink_metadata(reference, &real_metadata));
    CHECK(!d2r_cine_get_info(reference, &info));
    /* These are the real query-derived facts required by existing binding.
     * No binding registration or guest movie-object writes in this fixture. */
    d2r_cine_binding_info binding = {(uint32_t)info.w, (uint32_t)info.h,
        real_metadata.total_frames, real_metadata.header_dimension_mode};
    CHECK(binding.width == m.width && binding.height == m.height &&
        binding.total_frames == m.total_frames && binding.header_dimension_mode == m.dimension_mode);
    CHECK(real_metadata.valid & D2R_CINE_BINK_EXACT_RATE);
    CHECK(m.rate_num == real_metadata.rate_num && m.rate_den == real_metadata.rate_den);
    CHECK(!d2r_cine_frames(reference));
    d2r_cine_decoder_bridge *asserted = NULL;
    CHECK(d2r_cine_decoder_bridge_open(&asserted, bytes, (size_t)length,
        m.rate_num, m.rate_den, error, sizeof error) == D2R_CINE_BRIDGE_OK);
    d2r_cine_decoder_bridge_close(asserted);
    CHECK(m.rate_num < UINT32_MAX);
    CHECK(d2r_cine_decoder_bridge_open(&asserted, bytes, (size_t)length,
        m.rate_num + 1, m.rate_den, error, sizeof error) == D2R_CINE_BRIDGE_INVALID);
    CHECK(!asserted && error[0]);
#else
    CHECK(m.rate_num == 30000 && m.rate_den == 1001);
#endif
    d2r_cine_frame_session *s = NULL;
    CHECK(d2r_cine_frame_session_create(&s, &m, d2r_cine_decoder_bridge_source, b) == D2R_CINE_SESSION_OK);
    d2r_memory *mem = d2r_mem_reserve(); CHECK(mem != NULL);
    uint32_t mapped = (((m.width + 2) * 4 + 12) * (m.height + 2) + 4095) & ~4095u;
    CHECK(!d2r_mem_map(mem, 0x10000, mapped, D2R_PROT_READ | D2R_PROT_WRITE));
    d2r_cine_copy_frame f = {0};
    CHECK(d2r_cine_decoder_bridge_decode(b, 2, &f) == D2R_CINE_BRIDGE_UNSUPPORTED && !f.pixels);
    CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_NOT_DECODED);
    for (uint32_t i = 1; i <= m.total_frames; ++i) {
        uint64_t due = (uint64_t)(i - 1) * 1000000000u * m.rate_den / m.rate_num;
        CHECK(d2r_cine_frame_session_wait(s, due) == 0);
        if (i > 1) CHECK(d2r_cine_frame_session_wait(s, due - 1) == 1);
        CHECK(d2r_cine_frame_session_do_frame(s, due) == D2R_CINE_SESSION_OK);
        CHECK(d2r_cine_frame_session_do_frame(s, due) == D2R_CINE_SESSION_OK);
        CHECK(d2r_cine_decoder_bridge_decode(b, i, &f) == D2R_CINE_BRIDGE_OK);
        const uint8_t *rgba;
#ifndef D2R_CINE_BRIDGE_REAL
        CHECK(live->videos == i);
        CHECK(calls == 2 * i);
        const uint8_t authored[] = {(uint8_t)i, 37, 211, 255, 90, 12, 33, 77};
        rgba = authored;
        memset(live->rgba, 0, sizeof live->rgba); /* Bridge really retains a copy. */
#else
        rgba = reference_frame(reference);
        CHECK(d2r_cine_frames(reference) == (int)i);
#endif
        CHECK(!memcmp(f.pixels, rgba, f.capacity));
        if (i > 1) {
            d2r_cine_copy_frame rejected;
            CHECK(d2r_cine_decoder_bridge_decode(b, i - 1, &rejected) == D2R_CINE_BRIDGE_UNSUPPORTED);
            CHECK(!rejected.pixels && !memcmp(f.pixels, rgba, f.capacity));
        }
        check_copy(s, &f, mem, mapped, rgba);
        CHECK(d2r_cine_frame_session_next(s) == (i == m.total_frames ? D2R_CINE_SESSION_END : D2R_CINE_SESSION_OK));
    }
    CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_END);
    CHECK(d2r_cine_frame_session_do_frame(s, UINT64_MAX) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_decoder_bridge_terminal(b) == D2R_CINE_BRIDGE_OK);
    d2r_cine_frame_session_destroy(s); /* Session hold != observed decoder EOF. */
    CHECK(d2r_cine_decoder_bridge_decode(b, m.total_frames + 1, &f) == D2R_CINE_BRIDGE_END);
    CHECK(!f.pixels && !d2r_cine_decoder_bridge_error(b)[0]);
    CHECK(d2r_cine_decoder_bridge_decode(b, m.total_frames + 1, &f) == D2R_CINE_BRIDGE_END);
    CHECK(d2r_cine_decoder_bridge_terminal(b) == D2R_CINE_BRIDGE_END);
    CHECK(!d2r_mem_destroy(mem));
    d2r_cine_decoder_bridge_close(b);
#ifdef D2R_CINE_BRIDGE_REAL
    int rc = D2R_CINE_AUDIO;
    for (unsigned i = 0; i < 4096 && rc == D2R_CINE_AUDIO; ++i) {
        int kind, n; const uint8_t *rgba; const int16_t *pcm; double pts;
        rc = d2r_cine_next(reference, &kind, &rgba, &pts, &pcm, &n);
        if (rc == D2R_CINE_AUDIO) ++reference_audio;
    }
    CHECK(rc == D2R_CINE_EOF);
    printf("real bridge: PASS advertised=%u copied=%u audio_discarded_reference=%u EOF=true rate=%u/%u dimensions=%ux%u checks=%u\n",
        m.total_frames, m.total_frames, reference_audio, m.rate_num, m.rate_den, m.width, m.height, checks);
    d2r_cine_close(reference); free(bytes);
#else
    CHECK(opens == closes && !live);
    for (fault = 8; fault <= 14; ++fault) {
        b = open_authored();
        CHECK(!d2r_cine_decoder_bridge_metadata(b, &m));
        CHECK(d2r_cine_frame_session_create(&s, &m, d2r_cine_decoder_bridge_source, b) == D2R_CINE_SESSION_OK);
        d2r_cine_bridge_result want = D2R_CINE_BRIDGE_DECODE_ERROR;
        if (fault == 8) want = D2R_CINE_BRIDGE_EARLY_EOF;
        if (fault == 11) want = D2R_CINE_BRIDGE_EVENT_LIMIT;
        if (fault == 10) {
            CHECK(d2r_cine_frame_session_do_frame(s, 0) == D2R_CINE_SESSION_OK);
            CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_OK);
            CHECK(d2r_cine_frame_session_do_frame(s, 1) == D2R_CINE_SESSION_OK);
            d2r_cine_frame_session_destroy(s); s = NULL;
            CHECK(d2r_cine_decoder_bridge_decode(b, 3, &f) == D2R_CINE_BRIDGE_EXTRA_FRAME);
            want = D2R_CINE_BRIDGE_EXTRA_FRAME;
        } else {
            CHECK(d2r_cine_frame_session_do_frame(s, 0) == D2R_CINE_SESSION_SOURCE_ERROR);
            unsigned before = calls;
            CHECK(d2r_cine_frame_session_do_frame(s, 0) == D2R_CINE_SESSION_SOURCE_ERROR);
            CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_SOURCE_ERROR);
            CHECK(d2r_cine_decoder_bridge_decode(b, 1, &f) == want && !f.pixels);
            CHECK(calls == before);
            if (fault == 11) CHECK(live->calls == 4096);
        }
        CHECK(d2r_cine_decoder_bridge_terminal(b) == want);
        CHECK(d2r_cine_decoder_bridge_error(b)[0]);
        d2r_cine_frame_session_destroy(s);
        d2r_cine_decoder_bridge_close(b);
        CHECK(opens == closes && !live);
    }
    CHECK(d2r_cine_decoder_bridge_decode(NULL, 1, &f) == D2R_CINE_BRIDGE_INVALID);
    CHECK(!f.pixels);
    CHECK(d2r_cine_decoder_bridge_metadata(NULL, &m) == -1 && !m.known);
    d2r_cine_decoder_bridge_close(NULL);
    printf("authored bridge: PASS checks=%u opens=%u closes=%u (failure cleanup; not codec proof)\n", checks, opens, closes);
#endif
    return 0;
}
