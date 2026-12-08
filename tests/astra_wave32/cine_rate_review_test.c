/* Authored metadata-only review: no game bytes and no payload decoding. */
#include "../../platform/host/cine_ffmpeg.c"
#include <assert.h>
#include <stddef.h>

_Static_assert(sizeof(d2r_cine_bink_metadata) == 20, "rebuild native callers");
_Static_assert(offsetof(d2r_cine_bink_metadata, rate_num) == 12, "old prefix");
_Static_assert(offsetof(d2r_cine_bink_metadata, rate_den) == 16, "rate tail");

static void word(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

int main(void) {
    /* One 8-byte authored frame extent; never passed to the decoder. */
    uint8_t bytes[60] = {'B', 'I', 'K', 'i'};
    const uint32_t words[] = {52, 1, 8, 1, 320, 200, 1, 1, 0, 0, 53, 61};
    for (unsigned i = 0; i < sizeof words / sizeof *words; ++i)
        word(bytes + 4 + 4 * i, words[i]);
    d2r_cine_memsrc src = {bytes, sizeof bytes, 0};
    AVInputFormat format = {.name = "bink"};
    AVStream stream = {.duration = 1};
    AVStream *streams[] = {&stream};
    AVFormatContext fmt = {.iformat = &format, .nb_streams = 1, .streams = streams};
    AVCodecContext codec = {.codec_id = AV_CODEC_ID_BINKVIDEO,
        .codec_tag = 0x694b4942, .width = 320, .height = 200};
    d2r_cine cine = {.src = &src, .fmt = &fmt, .vctx = &codec};
    struct {
        uint32_t before;
        d2r_cine_bink_metadata out;
        uint32_t after;
    } guarded = {.before = 0x12345678, .after = 0x87654321};
    const struct {
        uint32_t num, den;
        int tb_num, tb_den;
        int64_t duration;
        int exact;
    } cases[] = {
        /* Maximal product, including a deliberately unreduced clock. */
        {UINT32_MAX, UINT32_MAX, INT32_MAX, INT32_MAX, 1, 1},
        /* Adjacent products must not become equal through float rounding. */
        {UINT32_MAX, UINT32_MAX - 1, INT32_MAX, INT32_MAX, 1, 0},
        {UINT32_MAX, UINT32_MAX, INT32_MAX - 1, INT32_MAX, 1, 0},
        /* Correct movie duration alone does not establish one tick/frame. */
        {12, 1, 1, 24, 2, 0},
        {12, 1, 2, 24, 1, 1}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        word(bytes + 28, cases[i].num);
        word(bytes + 32, cases[i].den);
        stream.time_base = (AVRational){cases[i].tb_num, cases[i].tb_den};
        stream.duration = cases[i].duration;
        cine_cache_bink_metadata(&cine);
        memset(&guarded.out, 0xa5, sizeof guarded.out);
        assert(d2r_cine_get_bink_metadata(&cine, &guarded.out) == 0);
        assert(guarded.out.valid == (cases[i].exact ? 7u : 3u));
        assert(guarded.out.total_frames == 1 && !guarded.out.header_dimension_mode);
        assert(guarded.out.rate_num == (cases[i].exact ? cases[i].num : 0));
        assert(guarded.out.rate_den == (cases[i].exact ? cases[i].den : 0));
        assert(guarded.before == 0x12345678 && guarded.after == 0x87654321);
    }
    /* Final successful cache above must not survive an early identity failure. */
    cine.src = NULL;
    cine_cache_bink_metadata(&cine);
    for (unsigned i = 0; i < 2; ++i) {
        memset(&guarded.out, 0xa5, sizeof guarded.out);
        assert(d2r_cine_get_bink_metadata(i ? NULL : &cine, &guarded.out) == -1);
        assert(!guarded.out.valid && !guarded.out.total_frames);
        assert(guarded.out.header_dimension_mode == UINT32_MAX);
        assert(!guarded.out.rate_num && !guarded.out.rate_den);
        assert(guarded.before == 0x12345678 && guarded.after == 0x87654321);
    }
    puts("cine_rate_review: PASS (5 boundary clocks, early cache reset, 20-byte caller guards)");
    return 0;
}
