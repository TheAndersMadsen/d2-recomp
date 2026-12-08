/* cine.h — native cinematic player: D2's Bink (.bik) / Smacker (.smk)
 * decoded with FFmpeg (dynamic link, LGPL — see docs/reversing/CINEMATICS.md)
 * and presented through the SDL3 host (host_video.h / sdl_video.c).
 *
 * Shape of the API:
 *   - the caller reads the whole video file out of the MPQ stack
 *     (d2r_mpq_stack_read) and hands the bytes to d2r_cine_open_memory;
 *     a custom AVIOContext reads/seekss over the buffer. No temp files.
 *   - d2r_cine_next() walks the file interleaved: one call yields either a
 *     VIDEO frame (converted to RGBA — on little-endian each uint32 is the
 *     d2r 0xAABBGGRR layout, exactly what the video backend's 32-bit shadow
 *     and SDL_PIXELFORMAT_ABGR8888 expect) or an AUDIO chunk (resampled to
 *     the SDL device format, S16 stereo @ D2R_CINE_AUDIO_RATE).
 *   - timing is by PTS: the caller paces VIDEO frames with the returned
 *     pts (seconds from stream start). Audio goes to a FIFO (SDL audio
 *     stream / WAV dump) as it decodes — D2 cinematics interleave tightly,
 *     and the games' own Bink player did the same.
 *   - d2r_cine_request_skip() is the ESC/click path: the next d2r_cine_next
 *     returns EOF immediately without decoding further data.
 *
 * The output buffers (rgba / samples) are owned by the d2r_cine and stay
 * valid until the next d2r_cine_next or d2r_cine_close. The byte buffer
 * passed to open must stay valid and unchanged until d2r_cine_close (the
 * MPQ read path maps/mallocs it once; see d2r/mpq.h).
 *
 * Threading: one d2r_cine is single-threaded by design — the CLI and the
 * future game adapter call it from the thread that owns the renderer and
 * the audio stream.
 */
#ifndef D2R_HOST_CINE_H
#define D2R_HOST_CINE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Target audio format: the SDL3 device d2r_cine's clients open
 * (SDL_AUDIO_S16, 2 channels, D2R_CINE_AUDIO_RATE Hz). libswresample
 * converts every audio frame to exactly this. */
#define D2R_CINE_AUDIO_RATE 44100
#define D2R_CINE_AUDIO_CH   2

typedef struct d2r_cine d2r_cine;

typedef struct d2r_cine_info {
    int      w, h;          /* coded video size                           */
    double   fps;           /* guessed average frame rate (0 if unknown)  */
    double   duration;      /* seconds (container duration, 0 if unknown) */
    int      has_audio;     /* audio stream present                       */
    int      sample_rate;   /* SOURCE audio format (pre-resample)         */
    int      channels;
    char     vcodec[64];    /* FFmpeg decoder name, e.g. "binkvideo"      */
    char     acodec[64];    /* "" when has_audio == 0                     */
    uint64_t bytes;         /* input size handed to d2r_cine_open_memory  */
} d2r_cine_info;

/* ------------------------------------------------------------------ *
 * Memory byte source + AVIO-style callbacks.
 *
 * Exposed (instead of hidden inside cine_ffmpeg.c) so cine_test.c can
 * wrap them in its own AVIOContext (avio_alloc_context) and unit-test
 * the reader's edge cases — read past EOF, seeks inside/outside
 * [0,size], AVSEEK_SIZE — without any game data.
 * ------------------------------------------------------------------ */
typedef struct d2r_cine_memsrc d2r_cine_memsrc;

/* Borrows [data, data+len); the caller keeps it alive and unchanged. */
d2r_cine_memsrc *d2r_cine_memsrc_create(const uint8_t *data, size_t len);
void             d2r_cine_memsrc_free(d2r_cine_memsrc *s);
int64_t          d2r_cine_memsrc_size(d2r_cine_memsrc *s);

/* avio-style callbacks (opaque = d2r_cine_memsrc*):
 * read -> bytes read (0 = EOF, <0 error); seek -> new absolute offset
 * in [0,size], <0 on failure. whence: SEEK_SET/CUR/END plus the
 * AVSEEK_SIZE flag below (returns the total size). */
int     d2r_cine_memsrc_read(void *opaque, uint8_t *buf, int buf_size);
int64_t d2r_cine_memsrc_seek(void *opaque, int64_t offset, int whence);

/* The read_packet callback to hand to avio_alloc_context. Identical to
 * d2r_cine_memsrc_read except that EOF comes back as a negative value:
 * FFmpeg's fill_buffer treats a 0 return as EAGAIN and retries forever,
 * so a raw 0-at-EOF callback hangs the whole player at end of file.
 * (Found by cine_test, kept as a regression test.) */
int     d2r_cine_avio_read(void *opaque, uint8_t *buf, int buf_size);

/* Same value as FFmpeg's AVSEEK_SIZE (stable public ABI flag); spelled
 * out here so cine.h does not pull in FFmpeg headers. */
#define D2R_CINE_AVISEEK_SIZE 0x10000

/* ------------------------------------------------------------------ *
 * Player lifecycle
 * ------------------------------------------------------------------ */

/* Open a Bink/Smacker stream from memory. On failure returns -1 with a
 * message in err. The buffer is borrowed (see header comment). */
int  d2r_cine_open_memory(d2r_cine **out, const uint8_t *bytes, size_t len,
                          char *err, size_t errlen);
/* not d2r_cine_info — that name is the struct typedef */
int  d2r_cine_get_info(const d2r_cine *c, d2r_cine_info *out);
/* Separate Bink-only metadata; never inferred from fps/duration or progress.
 * EXACT means structurally validated advertised count, not payload validity.
 * Known mode encodings 0..5 retain their unshifted bits; this does not enable
 * scaling/pixel semantics. Unknown mode is UINT32_MAX, not known-zero. */
enum {
    D2R_CINE_BINK_EXACT_TOTAL_FRAMES = 1u,
    D2R_CINE_BINK_HEADER_MODE_VERIFIED = 2u,
    D2R_CINE_BINK_EXACT_RATE = 4u
};
typedef struct d2r_cine_bink_metadata {
    uint32_t valid;
    uint32_t total_frames;
    uint32_t header_dimension_mode;
    uint32_t rate_num, rate_den; /* raw frames/second rational; 0/0 if unknown */
} d2r_cine_bink_metadata;
/* Returns 0 when count is valid (mode may independently remain unknown), -1
 * for invalid arguments, unsupported format/version or rejected structure.
 * EXACT_RATE independently requires the header rational to agree exactly with
 * the demuxer video clock and advertised duration in frame ticks. No guessed
 * fps, rounding, audio synchronization or vendor timer parity is implied.
 * Raw rate words are retained (not reduced). Callers must widen arithmetic.
 * Every non-NULL out resets count/rate/valid to zero and mode to UINT32_MAX.
 * Cached at successful open from immutable movie-origin bytes, with decoder
 * format/version/dimension agreement. See docs/fleet/CINE_METADATA_QUERY.md
 * for extent/index limits and CINE_RATE.md for rate provenance. General
 * get_info is unchanged. Rebuild consumers: this native result struct grew. */
int d2r_cine_get_bink_metadata(const d2r_cine *c,
                              d2r_cine_bink_metadata *out);
void d2r_cine_close(d2r_cine *c);

/* ------------------------------------------------------------------ *
 * Interleaved decode: one call -> one event
 * ------------------------------------------------------------------ */
enum {
    D2R_CINE_EOF   = 0,   /* end of stream (or skip requested)          */
    D2R_CINE_VIDEO = 1,   /* *rgba: w*h*4 RGBA, *pts seconds from start */
    D2R_CINE_AUDIO = 2,   /* *samples: *n S16 interleaved frames        */
    D2R_CINE_ERROR = -1,  /* decode failed; see d2r_cine_errstr         */
};

int d2r_cine_next(d2r_cine *c, int *kind,
                  const uint8_t **rgba, double *pts,
                  const int16_t **samples, int *n);
/* Returns the event kind itself (D2R_CINE_VIDEO/AUDIO/EOF/ERROR) —
 * NOT 0 on success — and mirrors it through *kind. */

/* ESC / click: stop at the next d2r_cine_next. Idempotent. */
void d2r_cine_request_skip(d2r_cine *c);
int  d2r_cine_skip_requested(const d2r_cine *c);

/* Video frames decoded so far (diagnostics / --frames accounting). */
int  d2r_cine_frames(const d2r_cine *c);
const char *d2r_cine_errstr(const d2r_cine *c);

/* ------------------------------------------------------------------ *
 * Letterbox blit (pure, SDL-free — unit-tested in cine_test.c).
 *
 * fit: scale = min(dst_w/src_w, dst_h/src_h), floored to an integer at
 * >= 1x (crisp pixels, same rule as the host's d2r_host_fit_view),
 * fractional only below 1x; centered; never exceeds the destination.
 * blit: nearest-neighbour copy of an RGBA frame into dst[dst_w*dst_h]
 * (uint32 0xAABBGGRR on LE) at the fitted rectangle; the rest of dst is
 * left untouched (caller clears to opaque black once).
 * ------------------------------------------------------------------ */
void d2r_cine_fit(int dst_w, int dst_h, int src_w, int src_h,
                  int *x, int *y, int *w, int *h);
void d2r_cine_blit(uint32_t *dst, int dst_w, int dst_h,
                   const uint8_t *rgba, int src_w, int src_h);

#ifdef __cplusplus
}
#endif
#endif /* D2R_HOST_CINE_H */
