/* d2r/font_tbl.h — Diablo II font-table (.tbl) minimal reader.
 *
 * NOT a string table: font .tbls (data\local\font\*\*.tbl) share the
 * extension with the string tables of d2r/tbl.h but are a completely
 * different format — a fixed 12-byte header followed by N 14-byte glyph
 * records that map codepoints to DC6 sheet frames + cell metrics.
 *
 * Layout (docs/research/formats.md §6; layout facts cross-checked from
 * D2MOO D2WinFont.h (decompiled D2CharStrc/D2FontStrc), OpenD2
 * TBL_Font.hpp and riiablo FontTBL.java — no code copied; verified
 * against 14 real Latin tables extracted read-only from the 1.14d MPQs
 * under build/, all exactly 12 + 256*14 bytes):
 *
 *   header, 12 bytes, little-endian:
 *     char[5] signature   "Woo!\x01" (magic + version byte)
 *     u16     version     bytes 4-5, 0x0001 in every shipped table
 *     u32     locale      bytes 6-9 (0x01000000 in every Latin table;
 *                         semantics uncertain — exposed, not enforced)
 *     u8      height      byte 10 (interline spacing per OpenD2)
 *     u8      width       byte 11 (cell width per OpenD2 — uncertain)
 *   glyph_count × record, 14 bytes:
 *     u16 code        0x00  unicode codepoint (== record number in
 *                           stock Latin tables; order is NOT required)
 *     u8  —           0x02  unknown (0 in stock tables)
 *     u8  width       0x03  glyph cell width == advance width
 *     u8  height      0x04  glyph cell height
 *     u8  present     0x05  1 in stock tables (riiablo asserts it)
 *     u16 —           0x06  unknown (0 in stock tables)
 *     u16 frame       0x08  DC6 frame index in the paired font sheet
 *     u32 —           0x0A  unknown (0 in stock tables)
 *
 * There is NO record-count field: glyph_count is derived as
 * (len - 12) / 14, so a buffer truncated exactly at a record boundary
 * is indistinguishable from a valid shorter table — everything shorter
 * or misaligned is rejected. There is NO hash table: lookup is a
 * linear scan on the u16 code, first record wins on duplicates (the
 * game addresses glyphs by codepoint, not by name). Stock Latin fonts
 * ship code == record number == DC6 frame, but nothing here relies on
 * that identity — the DC6 frame reference is honored verbatim.
 *
 * The reader owns nothing: d2r_font_tbl_open borrows the caller's
 * buffer, no allocation, no globals, reentrant. The pair-sheet DC6 is
 * deliberately NOT loaded here (decoupling contract): callers open the
 * sheet through d2r_dc6_parse and index it with glyph.frame.
 */
#ifndef D2R_FONT_TBL_H
#define D2R_FONT_TBL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_FONT_TBL_HEADER_SIZE 12u
#define D2R_FONT_TBL_GLYPH_SIZE  14u

typedef enum d2r_font_tbl_err {
    D2R_FONT_TBL_OK = 0,
    D2R_FONT_TBL_ERR_ARG,       /* NULL handle/buffer                     */
    D2R_FONT_TBL_ERR_TRUNCATED, /* < header, or body not a 14-multiple    */
    D2R_FONT_TBL_ERR_BAD_MAGIC, /* signature != "Woo!\x01"                */
    D2R_FONT_TBL_ERR_NOT_FOUND, /* codepoint absent / record out of range */
} d2r_font_tbl_err;

typedef struct d2r_font_tbl {
    /* borrowed caller buffer; records live inside it                   */
    const uint8_t *data;
    size_t         len;
    /* header fields (little-endian, host-order widened)                */
    uint16_t       version;      /* bytes 4-5 (0x0001 in stock tables)  */
    uint32_t       locale;       /* bytes 6-9 (opaque metadata)         */
    uint8_t        height;       /* byte 10                             */
    uint8_t        width;        /* byte 11                             */
    uint32_t       glyph_count;  /* derived: (len - 12) / 14            */
} d2r_font_tbl;

typedef struct d2r_font_glyph {
    uint16_t code;     /* unicode codepoint the record maps              */
    uint8_t  width;    /* cell width == advance width                    */
    uint8_t  height;   /* cell height                                    */
    uint8_t  present;  /* raw byte @5; 1 in stock tables                 */
    uint16_t frame;    /* DC6 frame index in the paired font sheet       */
    uint32_t index;    /* record number (position in the file)           */
} d2r_font_glyph;

/* Validate signature + geometry and parse the header from a borrowed
 * buffer. Accepts header-only tables (glyph_count == 0). Returns
 * D2R_FONT_TBL_OK or an error code; on failure *t is zeroed. */
int d2r_font_tbl_open(d2r_font_tbl *t, const uint8_t *data, size_t len);

/* Number of glyph records: valid range for d2r_font_tbl_at. NULL
 * handle: 0. */
uint32_t d2r_font_tbl_count(const d2r_font_tbl *t);

/* Record-order access: n in [0, d2r_font_tbl_count(t)). Out-of-range n
 * is D2R_FONT_TBL_ERR_NOT_FOUND. `g` may be NULL (status only). */
int d2r_font_tbl_at(const d2r_font_tbl *t, uint32_t n,
                    d2r_font_glyph *g);

/* Codepoint lookup (linear scan, first record wins). Missing code is
 * D2R_FONT_TBL_ERR_NOT_FOUND. `g` may be NULL (membership test). */
int d2r_font_tbl_lookup(const d2r_font_tbl *t, uint16_t code,
                        d2r_font_glyph *g);

/* Sum of advance widths over a code-unit string (the D2Win text-width
 * primitive): missing codepoints contribute 0. NULL codes with n == 0
 * is 0; NULL table or (NULL codes, n > 0) is -1. */
long d2r_font_tbl_text_width(const d2r_font_tbl *t,
                             const uint16_t *codes, size_t n);

/* Error-code -> stable string ("ok", "bad argument", ...). */
const char *d2r_font_tbl_errstr(int err);

#ifdef __cplusplus
}
#endif

#endif /* D2R_FONT_TBL_H */
