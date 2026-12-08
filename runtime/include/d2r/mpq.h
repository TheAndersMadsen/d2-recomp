/* d2r/mpq.h — native MPQ v1/v2 archive reader (clean-room, host-side).
 *
 * Clean-room notice: written from the public MPQ format description
 * (StormDev wiki / StormLib docs) with MIT-licensed StormLib used as a
 * *format oracle* per ARCHITECTURE §9.2. No Blizzard or StormLib code is
 * transliterated. The sibling Python reader `tools/mpq.py` provides
 * extraction tooling; this reader provides a native asset-layer API.
 * Integration with the recompiled game remains a separate milestone.
 *
 * Scope (what the game actually ships):
 *   - headers at offset 0 or any 0x200 multiple (archives embedded in
 *     PE files / installer tomes), plus the v3 "(MPQ\x1b)" user-data
 *     header that points at the real header
 *   - format v1 (header 0x20) and v2 (header 0x2C, 64-bit table hi-words,
 *     hi block table); v3/v4 archive formats are rejected
 *   - encrypted hash/block tables ("(hash table)" / "(block table)" keys)
 *   - single-unit and sectored files, per-sector encryption, sector CRC
 *     tables (parsed for layout, contents not verified)
 *   - file keys: HashString(basename, 3); KEY_ADJUSTED (FIX_KEY):
 *     key = (key + block_offset) ^ file_size; sector i uses key + i,
 *     the sector offset table uses key - 1
 *   - decompression masks: 0x02 zlib, 0x08 PKWARE DCL implode, 0x10
 *     bzip2, 0x01 adaptive (FGK) huffman, 0x40/0x80 IMA-style ADPCM
 *     mono/stereo — chained exactly like Storm (bzip2, pkware, zlib,
 *     huffman, adpcm-stereo, adpcm-mono)
 *   - IMPLODE file flag (whole-file PKWARE DCL, no mask byte)
 *
 * Explicitly NOT supported (returns D2R_MPQ_ERR_UNSUPPORTED):
 *   patch files (FLAG_PATCH_FILE), sparse (0x20), LZMA (0x12).
 *
 * Archive byte ranges are checked against the mapped file before use.
 * The synthetic suite checks ordinary malformed/truncated inputs under
 * ASan/UBSan; this is not an exhaustive safety proof. Keep the archive
 * file unchanged while it is open (including when another process writes).
 *
 * Threading: separate archives can be opened concurrently. Close and
 * stack mutation require exclusive ownership. After an archive is opened,
 * read paths share no mutable state except the atomic statistics counters.
 * Readers must finish before the archive is closed; each enumeration
 * object belongs to one caller.
 *
 * Memory: the archive file is mapped read-only (mmap where available,
 * whole-file read fallback) and never modified. Mapped archive pages are
 * loaded on demand; the fallback allocates the complete archive. File buffers
 * are malloc'd and owned by the caller (free() them).
 *
 * Paths: names are matched Storm-style — ASCII case-insensitive and
 * '/' and '\\' are equivalent. Names live in a flat backslash namespace
 * ("data\global\palette\act1\pal.dat").
 */
#ifndef D2R_MPQ_H
#define D2R_MPQ_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ *
 * Error codes (non-zero on failure; d2r_mpq_errstr() names them)
 * ------------------------------------------------------------------ */
enum {
    D2R_MPQ_OK = 0,
    D2R_MPQ_ERR_ARG = 1,      /* NULL/out-arg misuse                          */
    D2R_MPQ_ERR_IO,           /* open/read/mmap of the archive file failed    */
    D2R_MPQ_ERR_NO_HEADER,    /* no plausible "MPQ\x1a" header found          */
    D2R_MPQ_ERR_BAD_HEADER,   /* header found but fields are inconsistent     */
    D2R_MPQ_ERR_TRUNCATED,    /* declared table/sector data beyond end of file*/
    D2R_MPQ_ERR_BAD_TABLE,    /* table failed decryption sanity check         */
    D2R_MPQ_ERR_NOT_FOUND,    /* no such file (or deleted marker)             */
    D2R_MPQ_ERR_UNSUPPORTED,  /* patch file / sparse / LZMA / v3/v4 header    */
    D2R_MPQ_ERR_DECOMPRESS,   /* corrupt compressed stream or size mismatch   */
    D2R_MPQ_ERR_NOMEM,
};

const char *d2r_mpq_errstr(int err);

/* Public-format HashString for diagnostics/fixtures. Types 0..3 are
 * table position, name A, name B, and file key. Invalid input returns 0. */
uint32_t d2r_mpq_hash_string(const char *name, unsigned type);

/* Block-table flags (format constants; exposed for diagnostics). */
#define D2R_MPQ_FLAG_EXISTS       0x80000000u
#define D2R_MPQ_FLAG_SINGLE_UNIT  0x01000000u
#define D2R_MPQ_FLAG_DELETE       0x02000000u
#define D2R_MPQ_FLAG_SECTOR_CRC   0x04000000u
#define D2R_MPQ_FLAG_PATCH        0x00100000u
#define D2R_MPQ_FLAG_ENCRYPTED    0x00010000u
#define D2R_MPQ_FLAG_KEY_ADJUSTED 0x00020000u
#define D2R_MPQ_FLAG_COMPRESS     0x00000200u /* masked multi-method     */
#define D2R_MPQ_FLAG_IMPLODE      0x00000100u /* whole-file PKWARE DCL   */

/* Compression mask bytes (first byte of a COMPRESS-flagged unit/sector). */
#define D2R_MPQ_MASK_HUFFMAN      0x01u
#define D2R_MPQ_MASK_ZLIB         0x02u
#define D2R_MPQ_MASK_PKWARE       0x08u
#define D2R_MPQ_MASK_BZIP2        0x10u
#define D2R_MPQ_MASK_SPARSE       0x20u /* unsupported                    */
#define D2R_MPQ_MASK_ADPCM_MONO   0x40u
#define D2R_MPQ_MASK_ADPCM_STEREO 0x80u
#define D2R_MPQ_MASK_LZMA         0x12u /* unsupported (zlib|bzip2 bits)  */

/* ------------------------------------------------------------------ *
 * Archive
 * ------------------------------------------------------------------ */
typedef struct d2r_mpq_archive d2r_mpq_archive;

/* Open an archive by path. Never returns partial state: on failure
 * *out is NULL after a failure with valid arguments. */
int d2r_mpq_open(d2r_mpq_archive **out, const char *path);
void d2r_mpq_close(d2r_mpq_archive *a);

/* Header-level info (cheap; parsed once at open). */
typedef struct d2r_mpq_info {
    uint32_t format_version;  /* raw header field: 0 = v1, 1 = v2          */
    uint64_t header_offset;   /* where the MPQ header was found in the file*/
    uint64_t sector_size;     /* 512 << block_size_shift                   */
    uint64_t hash_entries;
    uint64_t block_entries;
    uint64_t file_count;      /* EXISTS && !DELETE markers                 */
} d2r_mpq_info;

int d2r_mpq_get_info(const d2r_mpq_archive *a, d2r_mpq_info *out);

/* Does `name` resolve to an existing, non-deleted entry? 1/0. */
int d2r_mpq_has_file(const d2r_mpq_archive *a, const char *name);

/* Uncompressed size of `name` without reading it (block table fsize). */
int d2r_mpq_file_size(const d2r_mpq_archive *a, const char *name,
                      uint64_t *size_out);

/* Read and fully decode `name`. On success *data_out is a malloc'd buffer
 * of *size_out bytes PLUS one zero terminator (not counted in *size_out —
 * binary-safe, convenient for the listfile). Free with free(). With valid
 * arguments, failure sets *data_out = NULL and *size_out = 0. */
int d2r_mpq_read_file(const d2r_mpq_archive *a, const char *name,
                      uint8_t **data_out, uint64_t *size_out);

/* Per-archive decode statistics (atomic counters; safe from any thread). */
typedef struct d2r_mpq_stats {
    uint64_t files_read;
    uint64_t bytes_out;
    uint64_t stored;        /* units/sectors copied verbatim               */
    uint64_t zlib;
    uint64_t bzip2;
    uint64_t pkware;        /* DCL explode                                 */
    uint64_t huffman;
    uint64_t adpcm_mono;
    uint64_t adpcm_stereo;
} d2r_mpq_stats;

void d2r_mpq_get_stats(const d2r_mpq_archive *a, d2r_mpq_stats *out);

/* ------------------------------------------------------------------ *
 * Enumeration via (listfile)
 * ------------------------------------------------------------------ */
typedef struct d2r_mpq_enum d2r_mpq_enum;

/* Reads (listfile). Fails with NOT_FOUND when the archive has none. */
int d2r_mpq_enum_open(d2r_mpq_enum **out, const d2r_mpq_archive *a);
/* Next name that resolves in the hash table, NULL when done. The
 * returned pointer is valid until the enum is closed. */
const char *d2r_mpq_enum_next(d2r_mpq_enum *e);
void d2r_mpq_enum_close(d2r_mpq_enum *e);

/* ------------------------------------------------------------------ *
 * Archive priority stack (mount order, Storm-style)
 * ------------------------------------------------------------------ *
 * Archives pushed LATER win lookups (patch_d2.mpq mounted last, exactly
 * like Storm). Configure the stack before spawning reader threads.
 */
typedef struct d2r_mpq_stack d2r_mpq_stack;

int  d2r_mpq_stack_create(d2r_mpq_stack **out);
int  d2r_mpq_stack_push(d2r_mpq_stack *s, const char *path);
int  d2r_mpq_stack_count(const d2r_mpq_stack *s);
/* d2r_mpq_read_file semantics, resolved top-down; NOT_FOUND falls
 * through to lower archives, all other errors abort the search. */
int  d2r_mpq_stack_read(const d2r_mpq_stack *s, const char *name,
                        uint8_t **data_out, uint64_t *size_out);
int  d2r_mpq_stack_size(const d2r_mpq_stack *s, const char *name,
                        uint64_t *size_out);
int  d2r_mpq_stack_has(const d2r_mpq_stack *s, const char *name);
void d2r_mpq_stack_destroy(d2r_mpq_stack *s);

#ifdef __cplusplus
}
#endif
#endif /* D2R_MPQ_H */
