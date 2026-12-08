/* d2r wavfile test — synthetic fixtures only, no game data.
 *
 * Covers: exact PCM 8/16-bit decode (mono/stereo), chunk walking (unknown
 * chunks, odd sizes + pad, lying sizes), unsupported-format rejection,
 * IMA ADPCM mono/stereo block decoding (hand-computed expectations plus an
 * independently written reference decoder), truncated inputs, and a
 * deterministic PRNG fuzz loop. Run under ASan/UBSan in CI.
 */
#include "d2r/wavfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks;
static int g_failures;

#define CHECK(cond)                                                        \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_failures++;                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
        }                                                                  \
    } while (0)

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

/* ---------------- independent IMA reference decoder (test-side) -------- *
 * Re-statement of the public Intel IMA/DVI algorithm, structured
 * block-by-block (unlike the sample-at-a-time walk in wavfile.c) so a
 * shared typo cannot hide. Same public step/index tables. */
static const unsigned short ref_step[89] = {
      7,   8,   9,  10,  11,  12,  13,  14,  16,  17,  19,  21,  23,  25,
     28,  31,  34,  37,  41,  45,  50,  55,  60,  66,  73,  80,  88,  97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371,
    408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
   1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
   4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
  11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
  29794, 32767
};
static const int ref_idx_adj[16] = { -1, -1, -1, -1, 2, 4, 6, 8,
                                     -1, -1, -1, -1, 2, 4, 6, 8 };

static int ref_clamp16(long v)
{
    if (v > 32767)
        return 32767;
    if (v < -32768)
        return -32768;
    return (int)v;
}

/* Decode `len` bytes of IMA ADPCM (one or more `block_align`-sized blocks,
 * last one may be short) into out[cap]; returns the frame count written. */
static uint32_t ref_decode(const uint8_t *data, uint64_t len,
                           unsigned block_align, int stereo,
                           int16_t *out, uint64_t cap)
{
    int nch = stereo ? 2 : 1;
    long pred[2] = { 0, 0 };
    int idx[2] = { 0, 0 };
    uint64_t off = 0, nframes = 0;

    while (off < len) {
        uint64_t blen = block_align;
        uint64_t hdr = 4u * (unsigned)nch;
        uint64_t body, i;
        int c;

        if (blen > len - off)
            blen = len - off;
        if (blen < hdr)
            break;
        for (c = 0; c < nch; c++) {
            const uint8_t *h = data + off + (uint64_t)c * 4;
            pred[c] = (int16_t)le16(h);
            idx[c] = h[2] > 88 ? 88 : (int)h[2];
            if (nframes < cap)
                out[nframes * nch + c] = (int16_t)pred[c];
        }
        nframes++;
        body = blen - hdr;
        for (i = 0; i < body; i++) {
            uint8_t b = data[off + hdr + i];
            unsigned lo = b & 0x0Fu, hi = (unsigned)(b >> 4);
            if (stereo) {
                unsigned pair[2] = { lo, hi };
                for (c = 0; c < 2; c++) {
                    long step = ref_step[idx[c]];
                    long diff = (long)step >> 3;
                    unsigned n = pair[c];
                    if (n & 1)
                        diff += (long)step >> 2;
                    if (n & 2)
                        diff += (long)step >> 1;
                    if (n & 4)
                        diff += step;
                    pred[c] = ref_clamp16((n & 8) ? pred[c] - diff
                                                  : pred[c] + diff);
                    idx[c] += ref_idx_adj[n];
                    if (idx[c] < 0)
                        idx[c] = 0;
                    if (idx[c] > 88)
                        idx[c] = 88;
                    if (nframes < cap)
                        out[nframes * 2 + c] = (int16_t)pred[c];
                }
                nframes++;
            } else {
                unsigned pair[2] = { lo, hi };
                int k;
                for (k = 0; k < 2; k++) {
                    long step = ref_step[idx[0]];
                    long diff = (long)step >> 3;
                    unsigned n = pair[k];
                    if (n & 1)
                        diff += (long)step >> 2;
                    if (n & 2)
                        diff += (long)step >> 1;
                    if (n & 4)
                        diff += step;
                    pred[0] = ref_clamp16((n & 8) ? pred[0] - diff
                                                  : pred[0] + diff);
                    idx[0] += ref_idx_adj[n];
                    if (idx[0] < 0)
                        idx[0] = 0;
                    if (idx[0] > 88)
                        idx[0] = 88;
                    if (nframes < cap)
                        out[nframes] = (int16_t)pred[0];
                    nframes++;
                }
            }
        }
        off += blen;
    }
    return (uint32_t)nframes;
}

/* ---------------- fixture builder -------------------------------------- */
typedef struct {
    uint8_t *b;
    size_t len, cap;
} buf;

static void bput(buf *x, const void *p, size_t n)
{
    if (x->len + n > x->cap) {
        x->cap = (x->len + n) * 2 + 64;
        x->b = realloc(x->b, x->cap);
    }
    if (n != 0)
        memcpy(x->b + x->len, p, n);
    x->len += n;
}

static void bput32(buf *x, uint32_t v)
{
    uint8_t t[4];
    put32(t, v);
    bput(x, t, 4);
}

static void bput16(buf *x, uint16_t v)
{
    uint8_t t[2];
    put16(t, v);
    bput(x, t, 2);
}

/* fmt chunk body (PCM layout): tag, ch, rate, avg, align, bits */
static void bfmt(buf *x, uint16_t tag, uint16_t ch, uint32_t rate,
                 uint16_t align, uint16_t bits)
{
    bput(x, "fmt ", 4);
    bput32(x, 16);
    bput16(x, tag);
    bput16(x, ch);
    bput32(x, rate);
    bput32(x, rate * (uint32_t)ch * (bits / 8));
    bput16(x, align);
    bput16(x, bits);
}

static void bchunk(buf *x, const char *id, const uint8_t *body, size_t n)
{
    bput(x, id, 4);
    bput32(x, (uint32_t)n);
    bput(x, body, n);
    if (n & 1) {
        uint8_t pad = 0;
        bput(x, &pad, 1);
    }
}

static void riff_open(buf *x)
{
    x->b = NULL;
    x->len = 0;
    x->cap = 0;
    bput(x, "RIFF", 4);
    bput32(x, 0);            /* size fixed up later (advisory anyway) */
    bput(x, "WAVE", 4);
}

static void riff_close(buf *x)
{
    put32(x->b + 4, (uint32_t)(x->len - 8));
}

/* ---------------- tests ------------------------------------------------ */

static void test_args_and_garbage(void)
{
    d2r_wav *w = (d2r_wav *)0x1;
    static const uint8_t junk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };

    CHECK(d2r_wav_parse(NULL, 10, &w) == D2R_WAV_ERR_ARG);
    CHECK(d2r_wav_parse(junk, 8, NULL) == D2R_WAV_ERR_ARG);
    CHECK(d2r_wav_parse(NULL, 8, &w) == D2R_WAV_ERR_ARG && w == NULL);

    CHECK(d2r_wav_parse(junk, 0, &w) == D2R_WAV_ERR_FORMAT);
    CHECK(d2r_wav_parse(junk, 3, &w) == D2R_WAV_ERR_FORMAT);
    CHECK(d2r_wav_parse(junk, 8, &w) == D2R_WAV_ERR_FORMAT);

    {
        buf x;                      /* wrong RIFF form type */
        riff_open(&x);
        riff_close(&x);
        memcpy(x.b + 8, "JUNK", 4); /* overwrite the form field */
        CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_FORMAT);
        free(x.b);
    }
    {
        buf x;                      /* WAVE but no chunks at all */
        riff_open(&x);
        riff_close(&x);
        CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_CORRUPT);
        free(x.b);
    }
    d2r_wav_free(NULL);            /* must be a no-op */
}

static void test_pcm8_mono(void)
{
    /* 0x80 -> 0, 0x7F -> -256, 0x00 -> -32768, 0xFF -> (127 << 8) = 32512
     * (this parser scales unsigned 8-bit by <<8, not *257) */
    static const uint8_t pcm[4] = { 0x80, 0x7F, 0x00, 0xFF };
    static const int16_t want[4] = { 0, -256, -32768, 32512 };
    buf x;
    d2r_wav *w = NULL;

    riff_open(&x);
    bfmt(&x, 1, 1, 22050, 1, 8);
    bchunk(&x, "data", pcm, 4);
    riff_close(&x);
    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_OK);
    if (w != NULL) {
        CHECK(w->sample_rate == 22050);
        CHECK(w->channels == 1);
        CHECK(w->src_tag == 1);
        CHECK(w->src_bits == 8);
        CHECK(w->frame_count == 4);
        CHECK(memcmp(w->samples, want, sizeof(want)) == 0);
        d2r_wav_free(w);
    }
    free(x.b);
}

static void test_pcm16_stereo_chunks(void)
{
    /* 3 stereo frames; an unknown odd-size chunk with pad before and after
     * data, and a wrong RIFF size field. */
    static const uint8_t pcm[12] = {
        0x01, 0x00, 0xFF, 0xFF, 0x34, 0x12,
        0x00, 0x80, 0x24, 0x92, 0x49, 0xDB
    };
    buf x;
    d2r_wav *w = NULL;

    riff_open(&x);
    bfmt(&x, 1, 2, 44100, 4, 16);
    bchunk(&x, "JUNK", (const uint8_t *)"abc", 3);     /* odd + pad */
    bchunk(&x, "data", pcm, 12);
    bchunk(&x, "LIST", (const uint8_t *)"INFOxyz", 7); /* trailing, odd+pad */
    put32(x.b + 4, 7);              /* lie about the riff size */
    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_OK);
    if (w != NULL) {
        CHECK(w->sample_rate == 44100);
        CHECK(w->channels == 2);
        CHECK(w->frame_count == 3);
        CHECK(w->samples[0] == 1);
        CHECK(w->samples[1] == -1);
        CHECK(w->samples[2] == (int16_t)0x1234);
        CHECK(w->samples[3] == -32768);
        CHECK(w->samples[4] == (int16_t)0x9224);
        CHECK(w->samples[5] == (int16_t)0xDB49);
        d2r_wav_free(w);
    }
    free(x.b);
}

static void test_lying_and_missing(void)
{
    uint8_t pcm[8];
    buf x;
    d2r_wav *w = NULL;
    int i;

    for (i = 0; i < 8; i++)
        pcm[i] = (uint8_t)(i * 17);

    /* data declared as 1 MB but only 8 bytes present: decodes 2 frames */
    riff_open(&x);
    bfmt(&x, 1, 2, 8000, 4, 16);
    bput(&x, "data", 4);
    bput32(&x, 1000000);
    bput(&x, pcm, 8);
    riff_close(&x);
    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_OK);
    if (w != NULL) {
        CHECK(w->frame_count == 2);
        CHECK(w->samples[0] == (int16_t)(uint16_t)(17 << 8));
        CHECK(w->samples[1] == (int16_t)(uint16_t)(34 | (51 << 8)));
        d2r_wav_free(w);
    }
    free(x.b);

    /* WAVE with fmt but no data chunk */
    riff_open(&x);
    bfmt(&x, 1, 1, 8000, 2, 16);
    riff_close(&x);
    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_CORRUPT);
    free(x.b);

    /* fmt truncated mid-body */
    riff_open(&x);
    bput(&x, "fmt ", 4);
    bput32(&x, 16);
    bput16(&x, 1);
    bput16(&x, 1);
    riff_close(&x);
    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_TRUNCATED);
    free(x.b);
}

static void test_unsupported(void)
{
    d2r_wav *w = NULL;

    {
        buf x;                      /* 3 channels */
        riff_open(&x);
        bfmt(&x, 1, 3, 8000, 6, 16);
        bchunk(&x, "data", (const uint8_t *)"\0\0\0\0\0\0", 6);
        riff_close(&x);
        CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_UNSUPPORTED);
        free(x.b);
    }
    {
        buf x;                      /* 24-bit PCM */
        riff_open(&x);
        bfmt(&x, 1, 1, 8000, 3, 24);
        bchunk(&x, "data", (const uint8_t *)"\0\0\0", 3);
        riff_close(&x);
        CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_UNSUPPORTED);
        free(x.b);
    }
    {
        buf x;                      /* IEEE float */
        riff_open(&x);
        bfmt(&x, 3, 1, 8000, 4, 32);
        bchunk(&x, "data", (const uint8_t *)"\0\0\0\0", 4);
        riff_close(&x);
        CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_UNSUPPORTED);
        free(x.b);
    }
    {
        buf x;                      /* rate 0 */
        riff_open(&x);
        bfmt(&x, 1, 1, 0, 2, 16);
        bchunk(&x, "data", (const uint8_t *)"\0\0", 2);
        riff_close(&x);
        CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_ERR_CORRUPT);
        free(x.b);
    }
    {
        /* extensible wrapper around plain PCM parses fine */
        static const uint8_t pcm[4] = { 0x00, 0x10, 0x00, 0xF0 };
        uint8_t fmt[40];
        buf x;
        memset(fmt, 0, sizeof(fmt));
        put16(fmt + 0, 0xFFFE);
        put16(fmt + 2, 1);
        put32(fmt + 4, 48000);
        put32(fmt + 8, 96000);
        put16(fmt + 12, 4);
        put16(fmt + 14, 16);
        put16(fmt + 16, 22);        /* cbSize */
        put16(fmt + 18, 16);        /* valid bits */
        put32(fmt + 20, 3);         /* channel mask */
        put16(fmt + 24, 1);         /* subformat tag = PCM */
        riff_open(&x);
        bchunk(&x, "fmt ", fmt, 40);
        bchunk(&x, "data", pcm, 4);
        riff_close(&x);
        CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_OK);
        if (w != NULL) {
            CHECK(w->src_tag == 1 && w->src_bits == 16);
            CHECK(w->sample_rate == 48000 && w->channels == 1);
            CHECK(w->frame_count == 2);
            CHECK(w->samples[0] == 0x1000);
            CHECK(w->samples[1] == (int16_t)0xF000);
            d2r_wav_free(w);
        }
        free(x.b);
    }
}

static void test_ima_mono(void)
{
    /* One mono block: header {pred=0, index=0}, then nibbles
     * 7, 8, 15, 0, 4, 1 packed low-nibble-first into 3 bytes.
     * Hand-computed (diff always includes step>>3):
     *   n=7 : step  7, diff 0+7+3+1=11 -> pred  11, idx  8
     *   n=8 : step 16, diff 2, sign    -> pred   9, idx  7
     *   n=15: step 14, diff 1+14+7+3=25, sign -> pred -16, idx 15
     *   n=0 : step 31, diff 3          -> pred -13, idx 14
     *   n=4 : step 28, diff 3+28=31    -> pred  18, idx 16
     *   n=1 : step 34, diff 4+8=12     -> pred  30, idx 15 */
    static const int16_t hand[7] = { 0, 11, 9, -16, -13, 18, 30 };
    static const unsigned nibs[6] = { 7, 8, 15, 0, 4, 1 };
    uint8_t blk[7];
    uint8_t fmt[20];
    buf x;
    d2r_wav *w = NULL;
    int16_t ref[16];
    int i;

    memset(fmt, 0, sizeof(fmt));
    put16(fmt + 0, 0x11);
    put16(fmt + 2, 1);
    put32(fmt + 4, 11025);
    put32(fmt + 8, 11025 * 7);      /* avg bytes/sec (advisory) */
    put16(fmt + 12, 7);             /* block align: 4 hdr + 3 data */
    put16(fmt + 14, 4);             /* bits */
    put16(fmt + 16, 2);             /* cbSize */
    put16(fmt + 18, 7);             /* wSamplesPerBlock */

    blk[0] = 0x00;                  /* pred lo */
    blk[1] = 0x00;                  /* pred hi */
    blk[2] = 0;                     /* index */
    blk[3] = 0;                     /* reserved */
    for (i = 0; i < 3; i++)
        blk[4 + i] = (uint8_t)(nibs[i * 2] | (nibs[i * 2 + 1] << 4));

    riff_open(&x);
    bchunk(&x, "fmt ", fmt, 20);
    bput(&x, "data", 4);
    bput32(&x, 7);                  /* odd size -> pad byte */
    bput(&x, blk, 7);
    bput(&x, "\0", 1);
    riff_close(&x);

    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_OK);
    if (w != NULL) {
        CHECK(w->sample_rate == 11025);
        CHECK(w->channels == 1);
        CHECK(w->src_tag == 0x11 && w->src_bits == 4);
        CHECK(w->frame_count == 7);
        CHECK(memcmp(w->samples, hand, sizeof(hand)) == 0);
        CHECK(ref_decode(blk, 7, 7, 0, ref, 16) == 7);
        CHECK(memcmp(ref, w->samples, 7 * sizeof(int16_t)) == 0);
        d2r_wav_free(w);
    }
    free(x.b);
}

static void test_ima_stereo(void)
{
    /* Two stereo blocks; headers pred 0/0, index 0/0. Hand-computed:
     *   byte 0x34 -> L n=4: step  7, diff 7        -> L 7, idx 2
     *               R n=3: step  7, diff 3+1+0 = 4 -> R 4, idx -1 -> 0
     *   byte 0x08 -> L n=8: step  9, diff 1, sign  -> L 6, idx 1
     *               R n=0: step  7, diff 0         -> R 4, idx 0 */
    static const int16_t hand6[6] = { 0, 0, 7, 4, 6, 4 };
    static const unsigned nibs[8] = { 4, 3, 8, 0, 2, 5, 11, 14 };
    uint8_t blk[2][10];
    uint8_t fmt[20];
    buf x;
    d2r_wav *w = NULL;
    int16_t ref[64];
    int i, j;

    memset(fmt, 0, sizeof(fmt));
    put16(fmt + 0, 0x11);
    put16(fmt + 2, 2);
    put32(fmt + 4, 22050);
    put32(fmt + 8, 22050 * 10);
    put16(fmt + 12, 10);            /* 8 hdr + 2 data */
    put16(fmt + 14, 4);
    put16(fmt + 16, 2);
    put16(fmt + 18, 4);             /* 2 data bytes -> 2 frames/block */

    for (j = 0; j < 2; j++) {
        memset(blk[j], 0, 8);       /* L and R 4-byte headers */
        for (i = 0; i < 2; i++)
            blk[j][8 + i] = (uint8_t)(nibs[j * 4 + i * 2] |
                                      (nibs[j * 4 + i * 2 + 1] << 4));
    }

    riff_open(&x);
    bchunk(&x, "fact", (const uint8_t *)"\4\0\0\0", 4);   /* ignored */
    bchunk(&x, "fmt ", fmt, 20);
    bput(&x, "data", 4);
    bput32(&x, 0);                  /* empty first data chunk is skipped */
    bput(&x, "data", 4);
    bput32(&x, 20);
    bput(&x, blk[0], 10);
    bput(&x, blk[1], 10);
    riff_close(&x);

    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_OK);
    if (w != NULL) {
        CHECK(w->channels == 2 && w->src_tag == 0x11);
        CHECK(w->frame_count == 6);   /* 3 frames per block */
        CHECK(memcmp(w->samples, hand6, sizeof(hand6)) == 0);
        CHECK(ref_decode(blk[0], 20, 10, 1, ref, 64) == 6);
        CHECK(memcmp(ref, w->samples, 6 * 2 * sizeof(int16_t)) == 0);
        d2r_wav_free(w);
    }
    free(x.b);
}

static void test_ima_truncated_tail(void)
{
    /* A full block plus a 2-byte stub second block: the stub has no room
     * for a block header, so the decoder stops after block 1. */
    uint8_t fmt[20];
    uint8_t blk[8];
    buf x;
    d2r_wav *w = NULL;

    memset(fmt, 0, sizeof(fmt));
    put16(fmt + 0, 0x11);
    put16(fmt + 2, 1);
    put32(fmt + 4, 8000);
    put32(fmt + 8, 8000 * 8);
    put16(fmt + 12, 8);             /* 4 hdr + 4 data */
    put16(fmt + 14, 4);
    put16(fmt + 16, 2);
    put16(fmt + 18, 8);

    memset(blk, 0, sizeof(blk));
    blk[0] = 0x42;                  /* pred = 0x0042 */
    blk[4] = 0x21;                  /* nibbles 1, 2 */
    blk[5] = 0x43;                  /* nibbles 3, 4 */

    riff_open(&x);
    bchunk(&x, "fmt ", fmt, 20);
    bput(&x, "data", 4);
    bput32(&x, 10);                 /* 8 + a 2-byte stub block */
    bput(&x, blk, 8);
    bput(&x, blk, 2);
    riff_close(&x);

    CHECK(d2r_wav_parse(x.b, x.len, &w) == D2R_WAV_OK);
    if (w != NULL) {
        CHECK(w->frame_count == 9);       /* 1 header + 8 nibble samples */
        CHECK(w->samples[0] == 0x0042);
        d2r_wav_free(w);
    }
    free(x.b);
}

/* Deterministic xorshift PRNG for the fuzz loop. */
static uint32_t prng_state = 0x12345678u;

static uint32_t prng(void)
{
    uint32_t x = prng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    prng_state = x;
    return x;
}

static void test_fuzz(void)
{
    enum { ITER = 4000, MAXSZ = 1200 };
    uint8_t seed[MAXSZ + 16];
    size_t seed_len;
    buf x;
    int i;

    /* Build a valid 16-bit stereo wav to mutate. */
    riff_open(&x);
    bfmt(&x, 1, 2, 22050, 4, 16);
    {
        uint8_t pcm[64];
        for (i = 0; i < 64; i++)
            pcm[i] = (uint8_t)(i * 5 + 1);
        bchunk(&x, "data", pcm, 64);
    }
    riff_close(&x);
    memcpy(seed, x.b, x.len);
    seed_len = x.len;
    free(x.b);

    for (i = 0; i < ITER; i++) {
        uint8_t tmp[MAXSZ + 16];
        size_t n;
        d2r_wav *w = NULL;
        switch (i % 3) {
        case 0:                    /* fully random bytes */
            n = prng() % (MAXSZ + 1);
            {
                size_t j;
                for (j = 0; j < n; j++)
                    tmp[j] = (uint8_t)prng();
            }
            break;
        case 1:                    /* valid prefix, random tail */
            n = seed_len + prng() % 128;
            memcpy(tmp, seed, seed_len);
            {
                size_t j;
                for (j = seed_len; j < n; j++)
                    tmp[j] = (uint8_t)prng();
            }
            break;
        default:                   /* mutated valid file */
            n = seed_len;
            memcpy(tmp, seed, seed_len);
            {
                int m = (int)(prng() % 8) + 1;
                int k;
                for (k = 0; k < m; k++)
                    tmp[prng() % n] = (uint8_t)prng();
            }
            break;
        }
        if (d2r_wav_parse(tmp, n, &w) == D2R_WAV_OK)
            d2r_wav_free(w);
    }
    CHECK(1);                      /* reaching here means no crash/UB trap */
}

int main(void)
{
    test_args_and_garbage();
    test_pcm8_mono();
    test_pcm16_stereo_chunks();
    test_lying_and_missing();
    test_unsupported();
    test_ima_mono();
    test_ima_stereo();
    test_ima_truncated_tail();
    test_fuzz();

    printf("wavfile_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
