# TILE_BLIT — DT1 tile-block → indexed-surface blits (wave 44)
Owner: glm2-tile-blit. Composes the landed `dt1.c` decoder with
`raster.h` surface conventions; self-contained, no allocation.

## API (`runtime/include/d2r/tile_blit.h`)

```c
long d2r_tile_blit(d2r_surface *dst, size_t dst_bytes, int32_t dst_x,
                   int32_t dst_y, const d2r_dt1_block *block,
                   int32_t y_offset, int flip, int32_t orientation);
long d2r_tile_blit_stride(uint8_t *dst, size_t dst_bytes, uint32_t w, uint32_t h,
                          uint32_t pitch, int32_t dst_x, int32_t dst_y,
                          const d2r_dt1_block *b, int32_t y_offset, int flip);
long d2r_tile_blit_tile(d2r_surface *dst, size_t dst_bytes, int32_t dst_x,
                        int32_t dst_y, const d2r_dt1_tile *tile, int flip);
```
Returns pixels written or `-D2R_TILE_BLIT_ERR_*`; deterministic, int
math only; destination never read; malformed blocks error like
`d2r_dt1_decode_tile` (partial writes ok, documented).

## Block → surface geometry (as implemented, = dt1.c's layout)

    x' = dst_x + block.x + local_x     y' = dst_y + block.y + y_offset + row

- format 1 (isometric): exactly 256 px on 15 rows, width `nbpix`
  4..32..4 from column `xjump` 14,12,...,0,...,14; else (RLE)
  `(skip,run)` pairs, `(0,0)` advancing the cell row.
- transparency: index 0 never written (lower map layers survive).
- flip: mirrors local_x inside the block cell, `cell_w = grid_x`
  (32 when 0). The iso diamond is x-centered, so flips reverse values,
  not the footprint. DT1/DS1 have NO flip bit — callers choose.
- orientation: range-checked 0..19, advisory; geometry is solely
  `block->format`, matching the decoder (draw order is compose-tier).
- `y_offset` = wall shift (`-min_y` per `d2r_dt1_tile_block_extent`);
  `d2r_tile_blit_tile` applies it (extent scan seeds at the FIRST
  block's y — all-positive tiles still shift; real-tile regression).

## Test matrix (`runtime/src/tile_blit_test.c`, 14,354 checks)

Hand-exact RLE placement; transparency + layering punch-through; flip
mirror exactness vs an independent two-stage reference (materialize →
mirror → clip-copy) over 100-placement sweeps; every-pixel iso diamond
asserts + flip value reversal; 20 orientations identical + 5 rejected;
per-edge clipping; stride == surface across 3 pitches; validation
(NULL / pitch<w / short bytes / overflow / empty); malformed-input
errors; 3-block wall tile (extent shift, per-block equivalence, flip);
all-positive-y extent regression; double-blit determinism; 2×2 isometric
composition smoke — classic (j−i)·16 / (i+j)·8 stagger, zero-overlap
interlock proven against `|2c−31| + 2|2r−14| ≤ 32` membership math.

## Real-asset path (evidence under build/ only)

`smoke_real_dt1` over the asset-sweep extraction (READ-ONLY): 268 real
DT1s, 0 parse failures; **16,836 tiles byte-identical** between blit
and the per-block decode merge (342.7M canvas bytes); 6,285 flip-
verified vs an independent per-cell mirror; 108 zero-extent skipped.
Stock files never exercise later-block erase (transparent == overwrite
everywhere tested) — noted for `dt1-pixel-tier` (ACT-palette spot checks
successor; v4.1-decode files are future inputs).

## PROPOSALS — map-compose layer (successor lane)

1. Per DS1 cell: unpack wall/floor/shadow bitfields (formats.md §4),
   resolve (orientation, style, sequence, prop1), draw floors → walls
   → roofs/shadow via `d2r_tile_blit_tile` at ((j−i)·16, (i+j)·8);
   DS1 stores width−1/height−1.
2. A new `map_compose` module should own the orientation remap
   (`dirLookup`) + hidden bit; tile_blit stays geometry-only.
3. Per-row clip hoisting only if profiling demands it; never add
   dt1.c/raster.c symbol deps (breaks the per-module test link).
