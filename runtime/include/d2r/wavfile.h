/* d2r/wavfile.h — bounds-checked RIFF WAVE parser (host-side, SDL-free).
 *
 * Parses an in-memory WAV file (exactly the bytes d2r_mpq_read_file returns
 * for the game's .wav assets, or a loose file) into normalized signed 16-bit
 * PCM that the mixer (d2r/mixer.h) can consume directly.
 *
 * Supported input:
 *   - PCM (format tag 1), 8-bit unsigned or 16-bit signed LE, 1 or 2 channels
 *   - IMA ADPCM (tag 0x11), mono/stereo, for any file that still carries it
 *     after MPQ decompression (block header + nibble decoding, per spec)
 *   - WAVE_FORMAT_EXTENSIBLE (0xFFFE) wrappers of the above
 *   - extra/unknown chunks before, between and after `data`; odd chunk sizes
 *     with their pad byte; a `data` chunk whose declared size overruns the
 *     buffer (decoded from what is actually there)
 *
 * Robustness contract (this parses untrusted bytes): every chunk walk and
 * every sample read is bounds-checked against the buffer length; declared
 * sizes are hints, never trusted for allocation or reads. Malformed input
 * returns an error (or, for a short `data` chunk, a shorter decode) — it
 * cannot read out of bounds. Not an exhaustive safety proof; the synthetic
 * suite plus a deterministic fuzz loop run under ASan/UBSan.
 *
 * Rejected with D2R_WAV_ERR_UNSUPPORTED: >2 channels, PCM bits other than
 * 8/16, IEEE float, and any other format tag.
 *
 * Memory: d2r_wav_parse allocates the sample buffer; free it with
 * d2r_wav_free. No allocation is retained by the parser itself.
 */
#ifndef D2R_WAVFILE_H
#define D2R_WAVFILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    D2R_WAV_OK = 0,
    D2R_WAV_ERR_ARG = 1,      /* NULL pointer / out-arg misuse               */
    D2R_WAV_ERR_FORMAT,       /* not a RIFF WAVE file at all                 */
    D2R_WAV_ERR_CORRUPT,      /* WAVE shape but missing/invalid fmt or data  */
    D2R_WAV_ERR_TRUNCATED,    /* fmt chunk header or payload cut off         */
    D2R_WAV_ERR_UNSUPPORTED,  /* valid RIFF, unsupported codec/layout        */
    D2R_WAV_ERR_NOMEM,
};

const char *d2r_wav_errstr(int err);

/* Format tags as found in the fmt chunk (diagnostics; also returned for
 * the sub-format of a 0xFFFE extensible wrapper). */
#define D2R_WAV_TAG_PCM     1u
#define D2R_WAV_TAG_IMA     0x11u
#define D2R_WAV_TAG_EXTENSIBLE 0xFFFEu

typedef struct d2r_wav {
    uint32_t sample_rate;     /* Hz, >= 1                                    */
    uint16_t channels;        /* 1 or 2                                      */
    uint16_t src_tag;         /* effective format tag (PCM/IMA)              */
    uint16_t src_bits;        /* source bits per sample (8, 16; 4 for IMA)   */
    uint32_t frame_count;     /* decoded frames (per-channel sample groups)  */
    int16_t *samples;         /* interleaved s16, frame_count * channels     */
} d2r_wav;

/* Parse `size` bytes at `data`. On success *out is a heap d2r_wav (free
 * with d2r_wav_free). With valid arguments, failure leaves *out NULL. */
int d2r_wav_parse(const uint8_t *data, size_t size, d2r_wav **out);

/* Free a parsed wave (NULL is a no-op). */
void d2r_wav_free(d2r_wav *w);

#ifdef __cplusplus
}
#endif
#endif /* D2R_WAVFILE_H */
