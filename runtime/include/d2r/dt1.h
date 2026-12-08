/* d2r/dt1.h — Diablo II DT1 isometric tile-graphics parser/decoder.
 *
 * A DT1 bundles the floor/wall/roof tile bitmaps a DS1 level preset refers
 * to. Layout (docs/reversing/MAP_ASSETS.md; facts cross-checked against
 * the GPL reference trees — OpenDiablo2, Diablerie, OpenD2 — no code copied):
 *
 *   i32 version_major (7); i32 version_minor (6); 260B unknown;
 *   i32 number_of_tiles; i32 body_position (ABSOLUTE offset of tile headers);
 *   then per tile a 96-byte header, then 20-byte block headers and the
 *   encoded pixel data. Block pixel data lives at
 *   block_header_pointer + block.file_offset, where block_header_pointer is
 *   ABSOLUTE — tiles do NOT own adjacent block-header runs, so every tile is
 *   resolved through its own pointer (this is the DT1 trap).
 *
 * Blocks come in two encodings:
 *   format 0 (RLE): pairs (skip, run); (0,0) advances to the next row.
 *   format 1 (isometric): exactly 256 pixels forming a 32x15 diamond wedge
 *   (rows widen 4,8,...,32 then narrow 28,...,4; x starts at
 *   14,12,...,0,2,...,14). Any other format value is decoded as RLE, like
 *   the stock game does.
 *
 * Tile "height" is NEGATIVE for floors (the canvas is |height| tall); wall
 * blocks usually carry negative y positions that hang above the cell, so a
 * decode canvas is sized from the block extent (see
 * d2r_dt1_tile_block_extent) and shifted by -min_y.
 *
 * The parser is hardened: every field is bounds-checked; truncated or
 * hostile input returns an error code, never crashes or overruns.
 */
#ifndef D2R_DT1_H
#define D2R_DT1_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sanity caps — far above anything the game ships, but they stop absurd
 * malloc sizes from crafted headers before we ever touch pixel data. */
#define D2R_DT1_MAX_TILES         16384u
#define D2R_DT1_MAX_BLOCKS        256u   /* per tile                          */
#define D2R_DT1_MAX_TOTAL_BLOCKS  262144u
#define D2R_DT1_MAX_DIM           4096   /* tile width / |height|            */
#define D2R_DT1_MAX_BLOCK_BYTES   (4u << 20)
#define D2R_DT1_BLOCK_W           32     /* block grid cell                  */
#define D2R_DT1_BLOCK_H           32
#define D2R_DT1_ISO_BYTES         256u   /* exact size of an isometric block */
#define D2R_DT1_ISO_ROWS          15

/* Sub-tile flag bits (byte i of the 25-entry 5x5 sub-tile grid). */
enum {
    D2R_DT1_SUBT_BLOCK_WALK   = 1u << 0,
    D2R_DT1_SUBT_BLOCK_LOS    = 1u << 1,
    D2R_DT1_SUBT_BLOCK_JUMP   = 1u << 2,
    D2R_DT1_SUBT_BLOCK_PLAYER = 1u << 3,
    D2R_DT1_SUBT_UNKNOWN4     = 1u << 4,
    D2R_DT1_SUBT_BLOCK_LIGHT  = 1u << 5,
    D2R_DT1_SUBT_UNKNOWN6     = 1u << 6,
    D2R_DT1_SUBT_UNKNOWN7     = 1u << 7,
};

/* Tile orientation ("direction") values, DT1 header + DS1 orientation byte. */
enum {
    D2R_DT1_ORIENT_FLOOR          = 0,
    D2R_DT1_ORIENT_LEFT_WALL      = 1,
    D2R_DT1_ORIENT_RIGHT_WALL     = 2,
    D2R_DT1_ORIENT_NCORNER_RIGHT  = 3,
    D2R_DT1_ORIENT_NCORNER_LEFT   = 4,
    D2R_DT1_ORIENT_LEFT_END       = 5,
    D2R_DT1_ORIENT_RIGHT_END      = 6,
    D2R_DT1_ORIENT_S_CORNER       = 7,
    D2R_DT1_ORIENT_LEFT_DOOR      = 8,
    D2R_DT1_ORIENT_RIGHT_DOOR     = 9,
    D2R_DT1_ORIENT_SPECIAL1       = 10,
    D2R_DT1_ORIENT_SPECIAL2       = 11,
    D2R_DT1_ORIENT_PILLAR         = 12,
    D2R_DT1_ORIENT_SHADOW         = 13,
    D2R_DT1_ORIENT_TREE           = 14,
    D2R_DT1_ORIENT_ROOF           = 15,
    D2R_DT1_ORIENT_LOWER_LEFT     = 16, /* 16..19 = lower-wall equivalents  */
    D2R_DT1_ORIENT_LOWER_RIGHT    = 17,
    D2R_DT1_ORIENT_LOWER_NCORNER  = 18,
    D2R_DT1_ORIENT_LOWER_S_CORNER = 19,
};

typedef enum d2r_dt1_err {
    D2R_DT1_OK = 0,
    D2R_DT1_ERR_ARG,
    D2R_DT1_ERR_TRUNCATED,   /* buffer too small for the declared layout   */
    D2R_DT1_ERR_BAD_COUNT,   /* tile/block counts absurd or overflowing    */
    D2R_DT1_ERR_BAD_POINTER, /* body/block-header pointer outside buffer   */
    D2R_DT1_ERR_BAD_DIM,     /* tile dimensions beyond caps                */
    D2R_DT1_ERR_BAD_DATA,    /* encoded block data malformed/overruns      */
    D2R_DT1_ERR_NOMEM,
} d2r_dt1_err;

/* Accepts positive parse errors and negative decode errors. */
const char *d2r_dt1_errstr(int err);

typedef struct d2r_dt1_block {
    int16_t  x, y;      /* pixel position inside the tile bitmap          */
    uint8_t  grid_x, grid_y; /* v7.6 block-header bytes 6-7: NOT always
                              * 32x32 — iso floor tiles carry 0..4 subtile
                              * coords there (bytes 4-5 zero). Unused by
                              * the decode (keys off x/y/format only) and
                              * carried opaquely; see docs/fleet/
                              * DT1_PIXEL_TIER.md                        */
    int16_t  format;    /* 1 = isometric 256-px diamond, else RLE          */
    uint32_t length;    /* encoded byte count                              */
    const uint8_t *data;/* points into the parsed buffer (not owned)       */
} d2r_dt1_block;

typedef struct d2r_dt1_tile {
    int32_t  orientation;     /* "direction"; see D2R_DT1_ORIENT_*         */
    int16_t  roof_height;     /* roof-only downward anchor                 */
    uint16_t material_flags;  /* opaque terrain bits (lava/snow/...)       */
    int32_t  height;          /* NEGATIVE for floors; canvas is abs() tall */
    int32_t  width;           /* 160 floors / 96 walls in stock files      */
    int32_t  type;
    int32_t  style;
    int32_t  sequence;
    int32_t  rarity_frame_index;
    uint8_t  subtile_flags[25]; /* 5x5 grid, D2R_DT1_SUBT_* bits           */
    uint32_t block_count;
    d2r_dt1_block *blocks;    /* owning array (free with d2r_dt1_free)     */
    /* Count from the file before any v4.1 pool-exhaustion clamp. A
     * smaller block_count means missing graphics, even when decoding
     * returns a positive pixel count. Equality does not establish v4.1
     * mapping correctness: its sequential assignment is provisional. */
    uint32_t declared_block_count;
} d2r_dt1_tile;

typedef struct d2r_dt1 {
    const uint8_t *data;  /* borrowed; caller keeps the buffer alive       */
    size_t         len;

    int32_t  version_major;
    int32_t  version_minor;
    uint32_t body_position; /* absolute offset the tile headers were read  */
    uint32_t tile_count;
    d2r_dt1_tile *tiles;    /* owning array                                */
} d2r_dt1;

/* Parse header, tile headers and every block header. Encoded data is kept
 * as borrowed pointers into `data`. Non-7.6 versions parse fine (stock
 * files are 7.6; the mismatch is the caller's policy). Free an earlier
 * parse before reusing `out`; failure leaves it freeable. */
int d2r_dt1_parse(d2r_dt1 *out, const uint8_t *data, size_t len);

/* File convenience wrapper: reads the whole file, parses it, and hands both
 * the parsed struct and the owning buffer back (free buffer after
 * d2r_dt1_free). On error nothing is allocated. */
int d2r_dt1_from_file(d2r_dt1 *out, const char *path,
                      uint8_t **out_bytes, size_t *out_len);

void d2r_dt1_free(d2r_dt1 *d);

/* Extent of a tile's blocks: *min_y = min block.y, *max_y = max block.y +
 * D2R_DT1_BLOCK_H. Either pointer may be NULL. A floor's blocks sit at
 * y >= 0 with min_y 0; wall blocks usually hang above (min_y < 0), so the
 * natural decode canvas is width x (max_y - min_y) with shift -min_y. */
void d2r_dt1_tile_block_extent(const d2r_dt1_tile *t,
                               int32_t *min_y, int32_t *max_y);

/* Decode one tile into an 8-bit indexed canvas. The canvas is described by
 * `pitch` (>= tile width) and `canvas_h` rows; out_len must cover
 * pitch*canvas_h. The whole canvas is first cleared to 0 (transparent).
 * Block pixels land at x' = block.x + x and y' = block.y + y + y_offset
 * (pass y_offset = -min_y from d2r_dt1_tile_block_extent); writes outside
 * the canvas are clipped. Returns the number of pixels written or
 * -D2R_DT1_ERR_*. Output must not overlap the borrowed input; on error it
 * may be partially written. A nonnegative result does not establish
 * complete graphics: check declared_block_count against block_count for
 * parsed tiles, and treat v4.1 sequential placement as provisional. */
long d2r_dt1_decode_tile(const d2r_dt1_tile *t, uint8_t *out, size_t out_len,
                         uint32_t pitch, uint32_t canvas_h, int32_t y_offset);

/* Collect the indices of tiles matching (orientation, style, sequence) —
 * the DT1 lookup a renderer performs for every DS1 cell. Returns how many
 * were found (possibly > max; only max are written) or -D2R_DT1_ERR_*. */
long d2r_dt1_tile_find(const d2r_dt1 *d, int32_t orientation, int32_t style,
                       int32_t sequence, uint32_t *indices, uint32_t max);

#ifdef __cplusplus
}
#endif
#endif /* D2R_DT1_H */
