/* d2r/map_compose.h — DS1 level preset + DT1 tile set -> indexed surface
 * (the map-composition layer between the landed ds1.c/dt1.c decoders,
 * tile_blit.c blits and raster.c surfaces; TILE_BLIT.md §PROPOSALS 1-2).
 *
 * Composition model
 * -----------------
 * A DS1 is a grid of 32-bit tile references ("cells") in up to 4 wall, 2
 * floor, 1 shadow and (ignored here) 1 substitution layer stream; see
 * d2r/ds1.h. Every drawn layer instance resolves to one DT1 tile and is
 * blitted with d2r_tile_blit_tile at the isometric position of its cell:
 *
 *     cell (i, j) = (row i, column j), word grids[y * width + x]
 *     px = (j - i) * 16          py = (i + j) * 8 + <class y offset>
 *
 * (the classic 32x16 diamond stagger; y-stagger = 8 px per diagonal).
 * Wall tiles rise above their cell: d2r_tile_blit_tile applies the
 * -min-block-y extent shift internally, so the same (px, py) anchors the
 * wall base at the cell and hangs the body upward. DT1/DS1 carry no flip
 * bit — opts.flip is a caller policy mirrored through every blit.
 *
 * Layer resolution
 * ----------------
 *   floor stream s  -> lookup (orientation 0, style, sequence)
 *   shadow stream   -> lookup (orientation 13, style, sequence)
 *   wall stream s   -> orientation = d2r_ds1_orientation(orient word)
 *                      (the v<7 dirLookup is already folded in by the parse)
 * Lookup key fields come from the word bitfields (d2r_ds1_style/sequence/
 * prop1). d2r_dt1_tile_find candidates are searched across every tile set
 * in order and the pick is candidate[prop1 % candidate_count] — the DS1
 * prop1 byte as a deterministic variant/rarity selector. Zero candidates
 * or a resolved tile whose orientation is outside 0..19 is a MISS and
 * falls to opts.miss:
 *   D2R_MAP_MISS_SKIP  draw nothing (default)
 *   D2R_MAP_MISS_FILL  paint the 32x32 cell rect with opts.fill_index
 *                      (index 0 = DT1-transparent = deliberate no-op)
 *
 * Draw order (painter semantics, deterministic tie-breaking)
 * ----------------------------------------------------------
 * Classes FLOOR -> SHADOW -> WALL -> ROOF; within a class, streams in
 * index order, then cells row-major (i, then j). A wall-layer instance
 * whose resolved orientation is 15 (D2R_DT1_ORIENT_ROOF) belongs to the
 * ROOF class (drawn last), orientations 16..19 stay WALL. Later opaque
 * pixels overwrite earlier ones; index 0 is never written, so lower
 * layers survive transparent cells (tile_blit contract). The hidden bit
 * (word bit 31) skips that layer instance unless opts.draw_hidden; the
 * substitution stream is metadata and never drawn.
 *
 * View clipping
 * -------------
 * opts.view_x/view_y place the dst surface inside the full-map pixel
 * plane: the surface shows the rect [view_x, view_x + w) x [view_y,
 * view_y + h). Cells whose entire paint range (tile extents capped at
 * D2R_MAP_COMPOSE_CULL_PX, a wall can hang that far above its cell) fall
 * outside are culled; everything else blits translated and clips
 * per-pixel. A sub-region compose is therefore byte-identical to
 * composing the whole map and cropping — without materializing the whole.
 *
 * No allocation, no globals, deterministic int math (64-bit wide where
 * offsets could overflow). Caller-provided surface only; the surface is
 * never cleared (pre-fill background or compose over an existing frame).
 * Negative returns: -D2R_MAP_COMPOSE_ERR_* for argument/validation
 * failures (codes 1..4 share tile_blit's meanings); a malformed tile's
 * pixel data surfaces as -D2R_TILE_BLIT_ERR_FORMAT (-5) passthrough and
 * stops the walk (earlier writes remain, like tile_blit's contract).
 */
#ifndef D2R_MAP_COMPOSE_H
#define D2R_MAP_COMPOSE_H

#include "d2r/ds1.h"
#include "d2r/dt1.h"
#include "d2r/tile_blit.h"
#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Composition classes (opts.classes bitmask; 0 = all four). */
#define D2R_MAP_CLASS_FLOOR   0x1u
#define D2R_MAP_CLASS_SHADOW  0x2u
#define D2R_MAP_CLASS_WALL    0x4u
#define D2R_MAP_CLASS_ROOF    0x8u
#define D2R_MAP_CLASSES_ALL   0xFu

/* Per-stream subset masks (opts.floor_mask / opts.wall_mask; 0 = all).
 * Bit s enables layer stream s (floor s < D2R_DS1_MAX_FLOOR_LAYERS, wall
 * s < D2R_DS1_MAX_WALL_LAYERS). */
#define D2R_MAP_STREAMS_ALL   0xFFFFFFFFu

/* Conservative cell-cull margin in pixels: a resolved tile may hang at
 * most a DT1 max dimension above/beside its cell anchor. */
#define D2R_MAP_COMPOSE_CULL_PX 4096

typedef enum d2r_map_compose_err {
    D2R_MAP_COMPOSE_OK       = 0,
    D2R_MAP_COMPOSE_ERR_ARG      = 1, /* NULL map/dst, empty w/o indices  */
    D2R_MAP_COMPOSE_ERR_PITCH    = 2, /* dst->pitch < dst->w              */
    D2R_MAP_COMPOSE_ERR_OVERFLOW = 3, /* visible span overflows size_t    */
    D2R_MAP_COMPOSE_ERR_BOUNDS   = 4, /* dst_bytes shorter than the span  */
} d2r_map_compose_err;

typedef enum d2r_map_miss {
    D2R_MAP_MISS_SKIP = 0, /* unresolved cell reference draws nothing     */
    D2R_MAP_MISS_FILL,     /* paint the 32x32 cell rect with fill_index   */
} d2r_map_miss;

typedef struct d2r_map_compose_opts {
    uint32_t classes;    /* D2R_MAP_CLASS_* bits; 0 = all four            */
    uint32_t floor_mask; /* stream bitmask; 0 = all floor layers          */
    uint32_t wall_mask;  /* stream bitmask; 0 = all wall layers           */
    d2r_map_miss miss;   /* unresolved tile reference fallback            */
    uint8_t  fill_index; /* MISS_FILL color (0 = DT1-transparent no-op)   */
    uint8_t  flip;       /* mirror every blit (DS1 has no flip bit)       */
    uint8_t  draw_hidden;/* draw layer instances with word bit 31 set     */
    int32_t  view_x, view_y; /* full-map pixel coord of the dst origin    */
    int32_t  floor_y_offset, shadow_y_offset;   /* per-class y offsets    */
    int32_t  wall_y_offset, roof_y_offset;      /* added to (i+j)*8       */
} d2r_map_compose_opts;

typedef struct d2r_map_compose_stats {
    uint32_t cells_considered; /* layer instances evaluated (post-cull)   */
    uint32_t tiles_drawn;      /* successful d2r_tile_blit_tile calls     */
    uint32_t misses;           /* no resolvable tile (incl. orient > 19)  */
    uint32_t fills;            /* misses painted under MISS_FILL          */
    uint32_t hidden_skipped;   /* layer instances skipped via bit 31      */
} d2r_map_compose_stats;

/* Fill opts with the documented defaults (all classes/streams, SKIP,
 * no flip, view origin (0,0), zero offsets). */
void d2r_map_compose_opts_init(d2r_map_compose_opts *o);

/* House error strings; a -D2R_TILE_BLIT_ERR_FORMAT passthrough (-5)
 * returns tile_blit's wording. */
const char *d2r_map_compose_errstr(int err);

/* Compose `map` through one DT1 tile set onto `dst`. tileset may be NULL
 * (every cell misses). Returns pixels written or -D2R_MAP_COMPOSE_ERR_*;
 * stats (nullable) accumulates the resolution counters. */
long d2r_map_compose(const d2r_ds1 *map, const d2r_dt1 *tileset,
                     d2r_surface *dst, size_t dst_bytes,
                     const d2r_map_compose_opts *opts,
                     d2r_map_compose_stats *stats);

/* Whole-preset form over several tile sets (a DS1's file list names
 * multiple DT1s; candidates are searched set by set in order). Sets may
 * contain NULL elements (skipped); tilesets=NULL with tileset_count=0
 * composes with every cell missing (MISS_FILL layout previews). */
long d2r_map_compose_multi(const d2r_ds1 *map,
                           const d2r_dt1 *const *tilesets,
                           uint32_t tileset_count,
                           d2r_surface *dst, size_t dst_bytes,
                           const d2r_map_compose_opts *opts,
                           d2r_map_compose_stats *stats);

#ifdef __cplusplus
}
#endif
#endif /* D2R_MAP_COMPOSE_H */
