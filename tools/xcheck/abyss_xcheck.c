/* MIT. Differential runner: original upstream sources are linked from the
 * ignored reference clone, never vendored. One trusted local member/process.
 * FileManager is a test mount adapter; all decoders remain upstream originals.
 */
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>
#include "d2r/mpq.h"
#include "d2r/dc6.h"
#include "d2r/d2pal.h"
#include "d2r/wavfile.h"
#include "types/MPQ.h"
#include "types/DC6.h"
#include "types/Palette.h"
#include "types/Font.h"
#include "common/MpqStream.h"
#include "common/Logging.h"
#include "util/Crypto.h"

static MPQ *mounted;
static const char *member;
void Log_Message(enum LogLevel level, const char *file, int line, const char *fmt, ...) {
    if (level < LOG_LEVEL_WARN) return;
    fprintf(stderr, "%s:%d: ", file, line);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
}
const char *AbyssConfiguration_GetLocale(void) { return "eng"; }
MpqStream *FileManager_OpenFile(const char *path) {
    (void)path; /* Pin requested resource to the member chosen by the runner. */
    return MpqStream_Create(mounted, member);
}
static unsigned le16(const uint8_t *p) { return p[0] | ((unsigned)p[1] << 8); }
static int fail(const char *what) { fprintf(stderr, "MISMATCH %s\n", what); return 2; }
/* Upstream DC6Frame__Decode always fills rows bottom-up (y starts at
 * height-1) and never reads the frame's flipped flag, while
 * d2r_dc6_decode_frame honors top-down storage for flipped frames. For a
 * flipped frame the oracle output is the vertical mirror of the native
 * decode, so a pixel comparison cannot validate orientation. That oracle
 * capability gap is classified explicitly as unsupported (exit 4), never a
 * pass, with the raw diff counters kept visible; a native decode error is a
 * genuine failure (exit 2) and is validated on every frame before any
 * unsupported verdict, so a flipped frame cannot mask one. */
static int dc6_check(const uint8_t *bytes, size_t len, uint64_t *frames) {
    d2r_dc6 d;
    DC6 *a = NULL;
    int rc = 0;
    if (d2r_dc6_parse(&d, bytes, len)) return fail("native DC6 parse");
    for (uint32_t i = 0; i < d.frame_count; ++i) {
        size_t n = (size_t)d.frames[i].width * d.frames[i].height;
        uint8_t *pixels = malloc(n ? n : 1);
        if (!pixels) { rc = 3; goto out; }
        long got = d2r_dc6_decode_frame(&d, i, pixels, n);
        free(pixels);
        if (got < 0) {
            fprintf(stderr, "frame=%u flip=%u native=%s\n", i, d.frames[i].flipped,
                    d2r_dc6_errstr((int)got));
            rc = fail("native DC6 decode");
            goto out;
        }
    }
    a = DC6_Load(member);
    if (!a) { rc = 3; goto out; }
    if (DC6_GetTotalFrameCount(a) != d.frame_count) { rc = fail("DC6 count"); goto out; }
    for (uint32_t i = 0; i < d.frame_count; ++i) {
        uint32_t w, h;
        int32_t x, y;
        DC6_GetFrameSize(a, i, &w, &h);
        DC6_GetFrameOffset(a, i, &x, &y);
        if (w != d.frames[i].width || h != d.frames[i].height ||
            x != d.frames[i].offset_x || y != d.frames[i].offset_y) {
            rc = fail("DC6 dimensions/offset");
            goto out;
        }
        size_t n = (size_t)w * h;
        uint8_t *pixels = malloc(n ? n : 1);
        if (!pixels) { rc = 3; goto out; }
        long got = d2r_dc6_decode_frame(&d, i, pixels, n);
        size_t diff = 0;
        if (got >= 0) {
            const uint8_t *reference = DC6_GetFramePixelData(a, i);
            for (size_t j = 0; j < n; ++j) diff += pixels[j] != reference[j];
        }
        free(pixels);
        if (got < 0) {
            fprintf(stderr, "frame=%u flip=%u native=%s\n", i, d.frames[i].flipped,
                    d2r_dc6_errstr((int)got));
            rc = fail("native DC6 decode");
            goto out;
        }
        if (d.frames[i].flipped) {
            fprintf(stderr, "frame=%u flip=%u diff=%zu/%zu\n", i, d.frames[i].flipped, diff, n);
            fprintf(stderr, "UNSUPPORTED DC6 flipped frame: upstream DC6Frame__Decode ignores flipped; orientation unverifiable\n");
            rc = 4;
            goto out;
        }
        if (diff) {
            fprintf(stderr, "frame=%u flip=0 diff=%zu/%zu\n", i, diff, n);
            rc = fail("DC6 pixels");
            goto out;
        }
        ++*frames;
    }
out:
    if (a) DC6_Destroy(&a);
    d2r_dc6_free(&d);
    return rc;
}
static int pal_check(const uint8_t *bytes, size_t len) {
    d2r_palette p;
    if (d2r_pal_from_dat(&p, bytes, len)) return fail("palette parse");
    Palette_Initialize();
    const Palette *a = Palette_Get("xcheck");
    uint8_t indices[256];
    uint32_t pixels[256];
    for (unsigned i = 0; i < 256; ++i) indices[i] = (uint8_t)i;
    d2r_palette_apply(&p, indices, pixels, 256);
    for (unsigned i = 0; i < 256; ++i) {
        /* Abyss is RRGGBBAA; native is AABBGGRR. Index-zero alpha differs
         * intentionally: Abyss bakes transparency; native chooses at draw. */
        uint32_t c = a->entries[i];
        if (d2r_rgba_r(pixels[i]) != (c >> 24) ||
            d2r_rgba_g(pixels[i]) != ((c >> 16) & 255) ||
            d2r_rgba_b(pixels[i]) != ((c >> 8) & 255) ||
            d2r_rgba_a(pixels[i]) != 255 || (c & 255) != (i ? 255u : 0u))
            return fail("palette channels");
    }
    Palette_Finalize();
    return 0;
}
static int font_check(const uint8_t *bytes, size_t len, uint64_t *glyphs) {
    /* No native font-TBL decoder exists. This is an explicitly labeled
     * independent layout check, not native font differential coverage. */
    if (len < 12 || (len - 12) % 14 || memcmp(bytes, "Woo!\1", 5)) {
        fprintf(stderr, "UNSUPPORTED non-Woo-v1 font table (layout precheck, not decoder mismatch)\n");
        return 4;
    }
    Font *f = Font_Load("xcheck");
    for (size_t i = 12; i < len; i += 14) {
        unsigned code = le16(bytes + i);
        size_t first = 12;
        while (first < i && le16(bytes + first) != code) first += 14;
        uint16_t frame;
        uint8_t w, h;
        Font_GetGlyphMetrics(f, (uint16_t)code, &frame, &w, &h);
        unsigned expected = le16(bytes + first + 8);
        if (expected == 65535) expected = 1;
        if (frame != expected || w != bytes[first + 3] || h != bytes[first + 4]) return fail("font metrics");
        ++*glyphs;
    }
    Font_Destroy(f);
    return 0;
}
static int wav_check(const uint8_t *bytes, size_t len, uint64_t *samples) {
    d2r_wav *w = NULL;
    if (d2r_wav_parse(bytes, len, &w)) return fail("native RIFF parse");
    SDL_AudioSpec spec;
    Uint8 *pcm = NULL;
    Uint32 n = 0;
    if (len > INT32_MAX || !SDL_LoadWAV_RW(SDL_RWFromConstMem(bytes, (int)len), 1, &spec, &pcm, &n))
        return fail("SDL RIFF parse");
    size_t count = (size_t)w->frame_count * w->channels;
    if (spec.freq != (int)w->sample_rate || spec.channels != w->channels) return fail("WAV format");
    if (spec.format == AUDIO_S16LSB) {
        if (n != count * 2) return fail("WAV sample count");
        for (size_t i = 0; i < count; ++i)
            if ((uint16_t)w->samples[i] != le16(pcm + i * 2)) return fail("WAV PCM16");
    } else if (spec.format == AUDIO_U8) {
        if (n != count) return fail("WAV PCM8 count");
        for (size_t i = 0; i < count; ++i)
            if (w->samples[i] != ((int)pcm[i] - 128) * 256) return fail("WAV PCM8");
    } else return fail("unsupported SDL WAV comparison format");
    *samples = count;
    SDL_FreeWAV(pcm);
    d2r_wav_free(w);
    return 0;
}
int main(int argc, char **argv) {
    if (argc != 4) { fprintf(stderr, "usage: %s archive member raw|dc6|pal|font|wav|list\n", argv[0]); return 3; }
    d2r_mpq_archive *native = NULL;
    int rc = d2r_mpq_open(&native, argv[1]);
    if (rc) { fprintf(stderr, "native open: %s\n", d2r_mpq_errstr(rc)); return 3; }
    if (!strcmp(argv[3], "list")) {
        d2r_mpq_enum *e = NULL;
        rc = d2r_mpq_enum_open(&e, native);
        if (rc) { fprintf(stderr, "list: %s\n", d2r_mpq_errstr(rc)); return 3; }
        const char *name;
        while ((name = d2r_mpq_enum_next(e))) puts(name);
        d2r_mpq_enum_close(e);
        d2r_mpq_close(native);
        return 0;
    }
    member = argv[2];
    uint8_t *bytes = NULL;
    uint64_t len = 0, frames = 0, glyphs = 0, samples = 0;
    rc = d2r_mpq_read_file(native, member, &bytes, &len);
    if (rc) { fprintf(stderr, "native read: %s\n", d2r_mpq_errstr(rc)); goto done; }
    if (!len || len > UINT32_MAX) { rc = 3; goto done; }
    crypto_init();
    mounted = MPQ_Load(argv[1]);
    if (!mounted) { fprintf(stderr, "upstream MPQ mount failed\n"); rc = 3; goto done; }
    MpqStream *s = MpqStream_Create(mounted, member);
    if (MpqStream_GetSize(s) != len) { MpqStream_Destroy(&s); rc = fail("MPQ file size"); goto done; }
    uint8_t *other = malloc((size_t)len);
    if (!other) { MpqStream_Destroy(&s); rc = 3; goto done; }
    if (MpqStream_Read(s, other, 0, (uint32_t)len) != len || memcmp(bytes, other, (size_t)len)) {
        free(other);
        MpqStream_Destroy(&s);
        rc = fail("MPQ bytes");
        goto done;
    }
    MpqStream_Destroy(&s);
    free(other);
    if (!strcmp(argv[3], "dc6")) rc = dc6_check(bytes, (size_t)len, &frames);
    else if (!strcmp(argv[3], "pal")) rc = pal_check(bytes, (size_t)len);
    else if (!strcmp(argv[3], "font")) rc = font_check(bytes, (size_t)len, &glyphs);
    else if (!strcmp(argv[3], "wav")) rc = wav_check(bytes, (size_t)len, &samples);
    else if (strcmp(argv[3], "raw")) { rc = 3; goto done; }
    if (rc) goto done;
    d2r_mpq_stats stats;
    d2r_mpq_get_stats(native, &stats);
    printf("{\"bytes\":%" PRIu64 ",\"frames\":%" PRIu64 ",\"glyphs\":%" PRIu64 ",\"samples\":%" PRIu64
           ",\"stored\":%" PRIu64 ",\"zlib\":%" PRIu64 ",\"bzip2\":%" PRIu64 ",\"pkware\":%" PRIu64
           ",\"huffman\":%" PRIu64 ",\"adpcm_mono\":%" PRIu64 ",\"adpcm_stereo\":%" PRIu64 "}\n",
           len, frames, glyphs, samples, stats.stored, stats.zlib, stats.bzip2, stats.pkware,
           stats.huffman, stats.adpcm_mono, stats.adpcm_stereo);
done:
    free(bytes);
    if (mounted) MPQ_Destroy(mounted);
    d2r_mpq_close(native);
    return rc;
}
