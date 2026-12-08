/* d2r/wavfile.c — RIFF WAVE parser. See d2r/wavfile.h for the contract.
 *
 * Implementation notes:
 *   - A tiny cursor type (rd) does every bounds-checked read; declared
 *     chunk sizes feed uint64 arithmetic so a 32-bit lie cannot wrap.
 *   - Unknown chunks are skipped, never interpreted. The walk stops at the
 *     first chunk header that does not fit the buffer.
 *   - 8-bit PCM is unsigned; converted to s16 by (b ^ 0x80) << 8.
 *   - IMA ADPCM (Intel/DVI, the standard .wav codec): mono blocks carry a
 *     4-byte header {pred:s16le, index:u8, reserved:u8}; stereo blocks two
 *     such 4-byte headers (left first). Each data byte holds one nibble per
 *     channel, low nibble = channel 0 first. Step/index tables are the
 *     public IMA format constants.
 */
#include "d2r/wavfile.h"

#include <stdlib.h>
#include <string.h>

const char *d2r_wav_errstr(int err)
{
    switch (err) {
    case D2R_WAV_OK:          return "ok";
    case D2R_WAV_ERR_ARG:     return "bad argument";
    case D2R_WAV_ERR_FORMAT:  return "not a RIFF WAVE file";
    case D2R_WAV_ERR_CORRUPT: return "corrupt wave structure";
    case D2R_WAV_ERR_TRUNCATED: return "truncated wave chunk";
    case D2R_WAV_ERR_UNSUPPORTED: return "unsupported wave format";
    case D2R_WAV_ERR_NOMEM:   return "out of memory";
    default:                  return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Bounds-checked reader
 * ------------------------------------------------------------------ */
typedef struct {
    const uint8_t *p;
    uint64_t n;      /* buffer length */
    uint64_t off;    /* cursor */
} rd;

static int rd_u16le(rd *r, uint16_t *out)
{
    if (r->off + 2 > r->n)
        return 0;
    *out = (uint16_t)(r->p[r->off] | ((uint16_t)r->p[r->off + 1] << 8));
    r->off += 2;
    return 1;
}

static int rd_u32le(rd *r, uint32_t *out)
{
    uint16_t lo, hi;
    if (!rd_u16le(r, &lo) || !rd_u16le(r, &hi))
        return 0;
    *out = (uint32_t)lo | ((uint32_t)hi << 16);
    return 1;
}

static int rd_skip(rd *r, uint64_t bytes)
{
    if (bytes > r->n - r->off)
        return 0;
    r->off += bytes;
    return 1;
}

/* ------------------------------------------------------------------ *
 * IMA ADPCM (public Intel/DVI format constants)
 * ------------------------------------------------------------------ */
static const int16_t ima_step_table[89] = {
      7,   8,   9,  10,  11,  12,  13,  14,  16,  17,  19,  21,  23,  25,
     28,  31,  34,  37,  41,  45,  50,  55,  60,  66,  73,  80,  88,  97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371,
    408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
   1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
   4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
  11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
  29794, 32767
};
static const int8_t ima_index_table[16] = { -1, -1, -1, -1, 2, 4, 6, 8,
                                            -1, -1, -1, -1, 2, 4, 6, 8 };

static int16_t ima_clamp(int32_t v)
{
    if (v > 32767)
        return 32767;
    if (v < -32768)
        return -32768;
    return (int16_t)v;
}

typedef struct {
    int32_t pred;
    int32_t index;
} ima_ch;

/* Decode one nibble for one channel; returns the decoded sample. */
static int16_t ima_nibble(ima_ch *c, unsigned nib)
{
    int32_t step = ima_step_table[c->index];
    int32_t diff = step >> 3;
    if (nib & 4)
        diff += step;
    if (nib & 2)
        diff += step >> 1;
    if (nib & 1)
        diff += step >> 2;
    if (nib & 8)
        c->pred -= diff;
    else
        c->pred += diff;
    c->pred = ima_clamp(c->pred);
    c->index += ima_index_table[nib];
    if (c->index < 0)
        c->index = 0;
    if (c->index > 88)
        c->index = 88;
    return (int16_t)c->pred;
}

/* ADPCM decode state for one parse. */
typedef struct {
    int16_t *out;
    uint64_t cap_frames;  /* output capacity in frames */
    uint64_t n_frames;    /* decoded so far            */
    uint16_t channels;
} ima_out;

/* Write one channel sample into the current frame WITHOUT advancing the
 * frame counter; ima_advance commits the frame. */
static int ima_slot(ima_out *o, uint32_t ch, int16_t s)
{
    if (o->n_frames >= o->cap_frames)
        return 0;                       /* capacity full: stop decoding */
    o->out[o->n_frames * o->channels + ch] = s;
    return 1;
}

static void ima_advance(ima_out *o)
{
    o->n_frames++;
}

/* Decode one ADPCM block at data[0..len); len is whatever is actually
 * available (the last block of a truncated file may be short). Returns 0
 * when the output capacity filled, 1 otherwise. */
static int ima_decode_block(ima_out *o, const uint8_t *data, uint64_t len)
{
    ima_ch ch[2];
    uint16_t nch = o->channels;
    uint64_t hdr = (nch == 2) ? 8u : 4u;
    uint64_t body;
    uint64_t i;

    if (len < hdr)
        return 1;                       /* nothing usable; ignore tail */

    for (i = 0; i < nch; i++) {
        const uint8_t *h = data + i * 4;
        ch[i].pred = (int16_t)((uint16_t)h[0] | ((uint16_t)h[1] << 8));
        ch[i].index = h[2];
        if (ch[i].index > 88)
            ch[i].index = 88;
        if (!ima_slot(o, (uint32_t)i, (int16_t)ch[i].pred))
            return 0;                    /* header predictor = first sample */
    }
    ima_advance(o);
    body = len - hdr;

    if (nch == 2) {
        for (i = 0; i < body; i++) {
            uint8_t b = data[hdr + i];
            if (!ima_slot(o, 0, ima_nibble(&ch[0], b & 0x0Fu)))
                return 0;
            if (!ima_slot(o, 1, ima_nibble(&ch[1], (unsigned)(b >> 4))))
                return 0;
            ima_advance(o);
        }
    } else {
        for (i = 0; i < body; i++) {
            uint8_t b = data[hdr + i];
            if (!ima_slot(o, 0, ima_nibble(&ch[0], b & 0x0Fu)))
                return 0;
            ima_advance(o);
            if (!ima_slot(o, 0, ima_nibble(&ch[0], (unsigned)(b >> 4))))
                return 0;
            ima_advance(o);
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ *
 * Parse
 * ------------------------------------------------------------------ */

int d2r_wav_parse(const uint8_t *data, size_t size, d2r_wav **out)
{
    rd r;
    uint32_t form = 0;
    uint16_t tag = 0, channels = 0, bits = 0, block_align = 0;
    uint32_t sample_rate = 0;
    int have_fmt = 0;
    uint64_t data_off = 0, data_len = 0;
    d2r_wav *w;

    if (out == NULL)
        return D2R_WAV_ERR_ARG;
    *out = NULL;
    if (data == NULL)
        return D2R_WAV_ERR_ARG;

    r.p = data;
    r.n = (uint64_t)size;
    r.off = 0;

    /* RIFF header; the riff_size field is advisory only, never trusted. */
    if (r.n < 12 || memcmp(r.p, "RIFF", 4) != 0)
        return D2R_WAV_ERR_FORMAT;
    r.off = 8;   /* skip "RIFF" + advisory size; form type is next */
    if (!rd_u32le(&r, &form) || form != 0x45564157u /* "WAVE", LE */)
        return D2R_WAV_ERR_FORMAT;

    /* Chunk walk. */
    while (r.off + 8 <= r.n) {
        const uint8_t *id = r.p + r.off;
        uint32_t csize = 0;
        uint64_t body;

        r.off += 4;
        if (!rd_u32le(&r, &csize))
            break;
        body = csize;
        if (body > r.n - r.off)
            body = r.n - r.off;          /* tolerate a lying size field */

        if (memcmp(id, "fmt ", 4) == 0 && !have_fmt) {
            rd f = r;
            uint32_t avg_bps = 0;
            uint16_t ext = 0;
            if (body < 16)
                return D2R_WAV_ERR_TRUNCATED;
            /* WORD tag; WORD channels; DWORD rate; DWORD avg bytes/sec;
             * WORD block align; WORD bits. */
            if (!rd_u16le(&f, &tag) || !rd_u16le(&f, &channels) ||
                !rd_u32le(&f, &sample_rate) ||
                !rd_u32le(&f, &avg_bps) || /* ignored */
                !rd_u16le(&f, &block_align) || !rd_u16le(&f, &bits))
                return D2R_WAV_ERR_TRUNCATED;
            if (tag == D2R_WAV_TAG_EXTENSIBLE) {
                /* cbSize(2) wValidBits(2) dwChannelMask(4) GUID(16);
                 * the GUID's first 2 bytes are the effective format tag. */
                if (body < 26)
                    return D2R_WAV_ERR_TRUNCATED;
                if (!rd_u16le(&f, &ext) || ext < 22)
                    return D2R_WAV_ERR_CORRUPT;
                if (!rd_skip(&f, 2) || !rd_skip(&f, 4) ||
                    !rd_u16le(&f, &tag))
                    return D2R_WAV_ERR_TRUNCATED;
            }
            have_fmt = 1;
        } else if (memcmp(id, "data", 4) == 0 && have_fmt && data_len == 0) {
            data_off = r.off;
            data_len = body;
        }
        /* skip body + pad byte (a missing pad at end of buffer is fine;
         * the loop condition keeps the cursor from being dereferenced) */
        r.off += body;
        if (csize & 1)
            r.off += 1;
    }

    if (!have_fmt)
        return D2R_WAV_ERR_CORRUPT;
    if (data_len == 0)
        return D2R_WAV_ERR_CORRUPT;
    if (sample_rate == 0)
        return D2R_WAV_ERR_CORRUPT;

    /* Validate the format against the supported set. */
    if (channels == 0 || channels > 2)
        return D2R_WAV_ERR_UNSUPPORTED;
    if (tag == D2R_WAV_TAG_PCM) {
        if (bits != 8 && bits != 16)
            return D2R_WAV_ERR_UNSUPPORTED;
    } else if (tag == D2R_WAV_TAG_IMA) {
        if (bits != 4)
            return D2R_WAV_ERR_UNSUPPORTED;
        if (block_align < (channels == 2 ? 8u : 4u))
            return D2R_WAV_ERR_CORRUPT;
    } else {
        return D2R_WAV_ERR_UNSUPPORTED;
    }

    w = calloc(1, sizeof(*w));
    if (w == NULL)
        return D2R_WAV_ERR_NOMEM;
    w->channels = channels;
    w->src_tag = tag;
    w->src_bits = bits;

    if (tag == D2R_WAV_TAG_PCM) {
        uint64_t bytes_per_frame = (uint64_t)channels * (bits / 8);
        uint64_t frames = data_len / bytes_per_frame;
        uint64_t total = frames * channels;
        uint64_t i;

        w->samples = malloc((size_t)(total * sizeof(int16_t)));
        if (w->samples == NULL) {
            free(w);
            return D2R_WAV_ERR_NOMEM;
        }
        if (bits == 16) {
            for (i = 0; i < total; i++) {
                w->samples[i] = (int16_t)((uint16_t)data[data_off + i * 2] |
                                ((uint16_t)data[data_off + i * 2 + 1] << 8));
            }
        } else {
            for (i = 0; i < total; i++)
                w->samples[i] =
                    (int16_t)((uint16_t)(data[data_off + i] ^ 0x80u) << 8);
        }
        w->frame_count = (uint32_t)frames;
    } else {
        ima_out o;
        uint64_t hdr = (channels == 2) ? 8u : 4u;
        uint64_t body_per_block =
            (block_align > hdr) ? (uint64_t)(block_align - hdr) : 0u;
        uint64_t blocks = data_len / block_align;
        uint64_t cap, off;
        uint64_t per_block;

        if (body_per_block == 0 || blocks == 0) {
            free(w);
            return D2R_WAV_ERR_CORRUPT;
        }
        /* A block yields one header frame plus 2 (mono) or 1 (stereo)
         * frames per data byte. */
        per_block = (channels == 2) ? (body_per_block + 1)
                                    : (body_per_block * 2u + 1u);
        cap = blocks * per_block;        /* bounded by data_len; no overflow */
        w->samples = malloc((size_t)(cap * channels * sizeof(int16_t)));
        if (w->samples == NULL) {
            free(w);
            return D2R_WAV_ERR_NOMEM;
        }
        o.out = w->samples;
        o.cap_frames = cap;
        o.n_frames = 0;
        o.channels = channels;
        off = 0;
        while (off < data_len) {
            uint64_t blk = block_align;
            if (blk > data_len - off)
                blk = data_len - off;    /* tolerate a short last block */
            if (blk < hdr)
                break;
            if (!ima_decode_block(&o, data + data_off + off, blk))
                break;
            off += blk;
        }
        w->frame_count = (uint32_t)o.n_frames;
    }

    w->sample_rate = sample_rate;
    *out = w;
    return D2R_WAV_OK;
}

void d2r_wav_free(d2r_wav *w)
{
    if (w == NULL)
        return;
    free(w->samples);
    free(w);
}
