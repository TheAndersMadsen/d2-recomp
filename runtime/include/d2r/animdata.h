/* d2r/animdata.h — Diablo II ANIMDATA.D2 parser.
 *
 * data\global\AnimData.d2 holds, for every unit animation in the game, the
 * frames-per-direction, the animation speed and the per-frame event
 * triggers (attack/missile/sound/skill), keyed by the COF base name
 * (e.g. "BAWLHTH"). The 411,104-byte stock file parses to exactly 2563
 * records (verified against 1.14d).
 *
 * Layout: 256 hash buckets stored back to back, bucket id = the COF-name
 * hash (sum of the uppercased name bytes mod 256 — every stock record
 * hashes to its containing bucket). Each bucket:
 *
 *   u32  record count            (stock max is 67)
 *   then count records:
 *     8B   name                  NUL-padded uppercase, name[7] must be 0
 *     u32  frames per direction
 *     u16  speed                 fps = speed * 25 / 256 (speed 256 = 25 fps)
 *     2B   zero padding
 *     144B event triggers        one byte per frame index; 0 = no event,
 *                                nonzero = trigger code on that frame
 *
 * The record size (8+4+2+2+144 = 160 bytes) and the strict block count are
 * what keep the format fuzz-safe to walk: everything is range-checked and
 * the parser never reads past `len` (animdata_test.c truncates/garbles a
 * fixture at every byte offset).
 */
#ifndef D2R_ANIMDATA_H
#define D2R_ANIMDATA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_ANIMDATA_BLOCKS            256u
#define D2R_ANIMDATA_BLOCK_MAX_RECORDS 67u
#define D2R_ANIMDATA_NAME_LEN          8u   /* on-disk, NUL included      */
#define D2R_ANIMDATA_EVENT_COUNT       144u
#define D2R_ANIMDATA_MAX_RECORDS                                              \
    (D2R_ANIMDATA_BLOCKS * D2R_ANIMDATA_BLOCK_MAX_RECORDS) /* 17152     */

/* Frame rate implied by a speed value, truncated to whole fps
 * (fps = speed * 25 / 256; speed 256 -> 25 fps). */
#define D2R_ANIMDATA_FPS(speed) ((uint32_t)(speed) * 25u / 256u)

typedef enum d2r_animdata_err {
    D2R_ANIMDATA_OK = 0,
    D2R_ANIMDATA_ERR_ARG,
    D2R_ANIMDATA_ERR_IO,        /* fopen/fread failure on the file variant */
    D2R_ANIMDATA_ERR_TRUNCATED, /* file shorter than the layout requires   */
    D2R_ANIMDATA_ERR_BAD_COUNT, /* bucket declares more than 67 records    */
    D2R_ANIMDATA_ERR_BAD_NAME,  /* 8-byte name without a NUL terminator    */
    D2R_ANIMDATA_ERR_TRAILING,  /* bytes left after the 256th bucket       */
    D2R_ANIMDATA_ERR_NOMEM,
} d2r_animdata_err;

const char *d2r_animdata_errstr(int err);

typedef struct d2r_animdata_record {
    char     name[D2R_ANIMDATA_NAME_LEN + 1]; /* NUL-terminated, uppercased
                                               * in the file; may be shorter
                                               * than 8 chars                */
    uint32_t frames_per_dir;
    uint32_t speed;                /* u16 in file; see D2R_ANIMDATA_FPS      */
    uint8_t  events[D2R_ANIMDATA_EVENT_COUNT]; /* [frame] -> trigger code    */
    uint32_t block;                /* provenance: 0..255                     */
    uint32_t index_in_block;
} d2r_animdata_record;

typedef struct d2r_animdata {
    d2r_animdata_record *records;  /* owned array, file order                */
    uint32_t record_count;
} d2r_animdata;

/* The COF-name hash: sum of uppercased byte values mod 256. Stock data
 * stores every record in the bucket this returns. */
uint8_t d2r_animdata_hash(const char *name);

/* Parse an ANIMDATA.D2 image. Copies everything (the input buffer may be
 * freed afterwards). Trailing bytes after the 256th bucket are rejected.
 * Free an earlier parse before reusing `out`. */
int d2r_animdata_parse(d2r_animdata *out, const uint8_t *data, size_t len);

/* File convenience wrapper. */
int d2r_animdata_from_file(d2r_animdata *out, const char *path);

void d2r_animdata_free(d2r_animdata *ad);

/* Case-insensitive lookup. `nth` selects among duplicate names (stock data
 * repeats names with different frame counts). Returns the record index or
 * -1 when absent; record_count() reports how many exist. */
long d2r_animdata_find(const d2r_animdata *ad, const char *name,
                       uint32_t nth);
uint32_t d2r_animdata_count(const d2r_animdata *ad, const char *name);

#ifdef __cplusplus
}
#endif
#endif /* D2R_ANIMDATA_H */
