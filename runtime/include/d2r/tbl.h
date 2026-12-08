/* d2r/tbl.h — Diablo II string-table (.tbl) minimal reader.
 *
 * Format (docs/research/formats.md §6; layout facts from OpenD2
 * TBL_Text.hpp and d2tbl text_dictionary.go — no code copied):
 *
 *   header, 21 bytes, little-endian:
 *     u16 CRC               (checksum; algorithm unspecified here — we
 *                            expose it as opaque metadata only)
 *     u16 NodesNumber       (string/record count, size of Indices[])
 *     u32 HashTableSize     (number of 17-byte hash nodes)
 *     u8  Version
 *     u32 DataStartOffset   (string-blob start per the writer; recorded,
 *                            not relied on — node region follows Indices)
 *     u32 HashMaxTries      (linear-probe budget)
 *     u32 FileSize          (declared size; recorded, not enforced — the
 *                            caller's buffer length is authoritative)
 *   u16 Indices[NodesNumber]  record number -> hash-node slot
 *   HashTableSize × node, 17 bytes:
 *     u8 Active   u16 Index   u32 HashValue   u32 KeyOffset
 *     u32 ValueOffset   u16 ValueLength
 *   Key/value offsets are ABSOLUTE file offsets. ValueLength INCLUDES
 *   the trailing NUL: the stored value is ValueLength-1 bytes.
 *
 * Named lookup uses the signed-byte ELF-style hash recovered from the
 * original 1.14b/1.14d engines (docs/fleet/W47_TBL_HASH.md), reduced
 * modulo HashTableSize, then linear probing with wraparound. Only
 * Active == 1 is eligible; stored HashValue is ignored. The first
 * exact, case-sensitive key match wins, returning node.Index. Inspect
 * at most min(HashMaxTries, HashTableSize) nodes (zero means no probes).
 * Empty names follow the same path, unlike the engine public wrapper.
 *
 * This reader separately preserves its legacy "#N" record-addressing
 * extension: every leading '#' selects decimal record parsing through
 * Indices[N], bypassing the probe budget. Malformed/out-of-range tails
 * miss; literal '#' names are not accessible by name through this API.
 * This extension is not the original engine named-helper policy.
 *
 * The reader owns nothing: d2r_tbl_open borrows the caller's buffer,
 * every returned view points into it and stays valid while it lives.
 * The buffer must remain unmodified.
 * No allocation, no globals, reentrant. All table geometry is bounds-
 * checked against the buffer length before use; malformed input yields
 * an error code, never a crash (tbl_test.c truncates/garbles a fixture
 * at every byte offset).
 */
#ifndef D2R_TBL_H
#define D2R_TBL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_TBL_HEADER_SIZE 21u
#define D2R_TBL_NODE_SIZE   17u

typedef enum d2r_tbl_err {
    D2R_TBL_OK = 0,
    D2R_TBL_ERR_ARG,        /* NULL handle/buffer or length mismatch      */
    D2R_TBL_ERR_TRUNCATED,  /* buffer smaller than header/tables claim    */
    D2R_TBL_ERR_BAD_TABLE,  /* absurd table geometry (HashTableSize == 0) */
    D2R_TBL_ERR_BAD_OFFSET, /* matched node's key/value offset out of range */
    D2R_TBL_ERR_NOT_FOUND,  /* key absent / probe budget exhausted        */
} d2r_tbl_err;

typedef struct d2r_tbl {
    /* borrowed caller buffer; all views point into it                  */
    const uint8_t *data;
    size_t         len;
    /* header fields (little-endian, host-order widened)                */
    uint16_t       crc;
    uint32_t       node_count;     /* NodesNumber: Indices[] entries     */
    uint32_t       hash_size;      /* HashTableSize: node array entries  */
    uint8_t        version;
    uint32_t       data_start;
    uint32_t       hash_max_tries;
    uint32_t       declared_size;  /* FileSize field (not enforced)      */
    /* derived views                                                    */
    const uint8_t *indices;        /* node_count × u16                   */
    const uint8_t *nodes;          /* hash_size × 17 bytes               */
    uint32_t       active_count;   /* nodes with Active == 1             */
} d2r_tbl;

/* Parse header + tables from a borrowed buffer. Returns D2R_TBL_OK or an
 * error code; on failure a non-NULL *t is left zeroed. */
int d2r_tbl_open(d2r_tbl *t, const uint8_t *data, size_t len);

/* Number of declared string records (the header's NodesNumber): the
 * valid range for d2r_tbl_at / "#N" addressing. Inactive records still
 * count here; t->active_count holds how many nodes are usable. NULL
 * handle: 0. */
uint32_t d2r_tbl_count(const d2r_tbl *t);

/* Key lookup (hash + probe, or "#N" record addressing). On hit stores
 * the record number (node.Index / parsed N), the value view and its
 * length (ValueLength-1, NUL excluded); any out pointer may be NULL.
 * Returns D2R_TBL_OK, D2R_TBL_ERR_NOT_FOUND or D2R_TBL_ERR_BAD_OFFSET. */
int d2r_tbl_lookup(const d2r_tbl *t, const char *key, uint32_t *record,
                   const char **value, uint32_t *value_len);

/* Record-order access: n in [0, d2r_tbl_count(t)) resolves record n
 * through Indices[n] (the same addressing as lookup("#N")) and returns
 * its record number, key and value views (any out pointer may be NULL).
 * Out-of-range n, or a record whose node is inactive, is
 * D2R_TBL_ERR_NOT_FOUND. */
int d2r_tbl_at(const d2r_tbl *t, uint32_t n, uint32_t *record,
               const char **key, const char **value, uint32_t *value_len);

/* Raw signed-byte ELF-style accumulator, before table-size reduction:
 * h = (h*16 + sign_extend(byte)) modulo 2^32; high = h & 0xF0000000;
 * h = (h ^ (high >> 24)) & 0x0FFFFFFF. Stop at NUL, preserve case.
 * NULL key hashes as empty. Host char signedness does not affect it. */
uint32_t d2r_tbl_hash_name(const char *key);

/* Error-code -> stable string ("ok", "bad argument", ...). */
const char *d2r_tbl_errstr(int err);

#ifdef __cplusplus
}
#endif

#endif /* D2R_TBL_H */
