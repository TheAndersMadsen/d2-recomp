# MAP_ASSETS.md — DT1 tile / DS1 level-preset decoder package

Owner: w13-map-assets (wave 13). Predecessors: w12-map-assets (rate-limited,
no result), asset-finisher (wave 10, mission of record). The runtime
package was inherited complete-but-uncommitted; wave 13 verified it end
to end (below) and repointed three stale `docs/reversing/MAP_FORMATS.md`
comment references to this file. No algorithmic changes were needed.

## What the package is

Deterministic, allocation-bounded parsers for the two Diablo II map
asset formats the level pipeline needs:

- **DT1** (`d2r/dt1.h`, `dt1.c`): tile graphics for floor/wall/roof
  tiles. Parses the 276-byte file header, per-tile 96-byte headers and
  per-block 20-byte headers, then decodes block pixel data into an
  8-bit indexed canvas.
- **DS1** (`d2r/ds1.h`, `ds1.c`): level preset "stamps" — a grid of
  32-bit tile references in layer-major streams, plus objects,
  substitution groups and NPC paths, for file versions 1..18.

Format facts below were cross-checked against the GPL reference trees
(OpenDiablo2, OpenD2, Diablerie) — no code copied; facts only.

## DT1 layout (stock files are version 7.6)

```
i32 version_major (7); i32 version_minor (6); 260B unknown;
i32 number_of_tiles; i32 body_position;      /* ABSOLUTE tile-header offset */
per tile: 96-byte header:
  i32 orientation ("direction")  @0
  i16 roof_height; u16 material_flags       @4
  i32 height (NEGATIVE for floors) @8;  i32 width @12
  i32 type @20; i32 style @24; i32 sequence @28; i32 rarity_frame_index @32
  25B subtile flags (5x5 grid) @40
  i32 block_header_pointer (ABSOLUTE) @72
  i32 block_header_size (opaque, unused) @76
  i32 number_of_blocks @80
per block: 20-byte header:
  i16 x; i16 y; u8 gridX=32; u8 gridY=32; i16 format; i32 length;
  i32 file_offset   /* relative to the tile's block_header_pointer */
```

The DT1 trap: every tile is reached through its **own**
`block_header_pointer`; nothing guarantees the per-tile block-header
runs are adjacent, so the parser never assumes it. Pixel data sits at
`block_header_pointer + block.file_offset`.

Block encodings:

- `format 1` — isometric: exactly 256 bytes forming a 32x15 diamond;
  row widths run 4,8,...,32,28,...,4 and x starts at
  14,12,...,0,2,...,14 (`k_xjump`/`k_nbpix` in `dt1.c`).
- anything else — RLE: `(skip, run)` byte pairs, `(0,0)` advances to
  the next row, matching the stock decoder's behavior.

Tile `height` is negative for floors (canvas is `-height` tall); wall
blocks usually carry negative `y` positions hanging above the cell.
`d2r_dt1_tile_block_extent` returns the block extent so a renderer can
size a canvas `width x (max_y - min_y)` and shift by `-min_y`.
`d2r_dt1_decode_tile` clips all writes to the caller's canvas, zeroes
it first, and returns the number of pixels written (negative `err` on
malformed data, e.g. an iso block declaring `< 256` bytes or an RLE run
overrunning the declared block length).

## DS1 version gates (versions 1..18)

| Gate | Field / behavior |
|---|---|
| always | i32 version; i32 width-1; i32 height-1 (parser adds 1 back) |
| v3+ (>2) | i32 file_count + NUL-terminated names (vestigial; they name the tileset a preset shipped with, often as `.tg1`) |
| v4+ (>3) | i32 wall_count (cap 4); before that the fixed 5-stream schema applies |
| v8+ (>7) | i32 act (raw stored value) |
| v9..13 | 8 unknown bytes after the file list, before the wall count |
| v10+ (>9) | i32 substitution_type; a substitution layer exists iff 1 or 2 |
| v16+ (>15) | i32 floor_count (cap 2) |
| v12+ (>11), subst 1/2 | v18+ (>17): u32 unknown2, then groups: i32 count, 5xi32 each |
| v15+ (>14) | NPCs: i32 count; per NPC i32 path_count,i32 x,i32 y then paths: i32 x,i32 y (+ i32 action iff v16+) |

v4+ stream order in the file: per wall layer `(Wall_i, Orientation_i)`,
then `Floor_i` per floor layer, then `Shadow`, then `Substitution` (if
present). Each stream is the whole grid row-major, **one u32 per layer
— layer-major, not tile-major**. Versions < 4 use the fixed schema
`Wall1, Floor1, Orientation1, Substitution, Shadow`.

Layer word bitfields (see the inline accessors in `ds1.h`):
`prop1[0:8) sequence[8:14) unknown1[14:20) style[20:26) unknown2[26:31) hidden[31]`.
Orientation words carry the tile orientation in the low byte. For
versions < 7 the parse folds the 25-entry direction lookup
(`k_dir_lookup` in `ds1.c`, matching OpenD2/OpenDiablo2) into the low
byte, so callers always read final orientation values.

## Hardening contract (both parsers)

- Every multi-byte read goes through bounds-checked little-endian
  helpers; truncated/hostile input returns an error code, never crashes
  or overruns.
- Counts, dimensions and pointers are capped before any allocation
  (`D2R_DT1_MAX_*`, `D2R_DS1_MAX_*`; real files sit far below the caps).
- Grid/streams beyond the buffer length fail with `ERR_TRUNCATED`;
  absurd values fail with `ERR_BAD_COUNT` / `ERR_BAD_SIZE` /
  `ERR_BAD_POINTER` / `ERR_BAD_DIM`.
- Failure leaves the output struct freeable; `*_free` is idempotent.
- Both `*_from_file` wrappers slurp and own the file bytes (free after
  `*_free`); they are self-contained so the fleet Makefile rule (test +
  module + `address_space.c`) links without extra dependencies.

## File inventory

| File | Role |
|---|---|
| `runtime/include/d2r/dt1.h` | DT1 API, caps, orientation/subtile enums |
| `runtime/src/dt1.c` | Bounds-checked DT1 parser + iso/RLE decoder |
| `runtime/src/dt1_test.c` | Synthetic exact-decode suites + every-byte fuzz; `FILE.dt1 [pal out.ppm [tile]]` real smoke |
| `runtime/include/d2r/ds1.h` | DS1 API, caps, bitfield accessors |
| `runtime/src/ds1.c` | Bounds-checked DS1 v1..18 parser |
| `runtime/src/ds1_test.c` | Synthetic per-version suites + every-byte fuzz; `FILE.ds1` real smoke |
| `docs/reversing/MAP_ASSETS.md` | This file |

## Verification (wave 13, all re-runnable)

Private builds (flags mirror the Makefile rule; `build/` is gitignored):

```
nice -n 10 gcc  -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
  -o build/w13-map-assets/dt1_test_gcc  runtime/src/dt1_test.c  runtime/src/dt1.c runtime/src/address_space.c
nice -n 10 clang -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
  -o build/w13-map-assets/dt1_test_clang runtime/src/dt1_test.c runtime/src/dt1.c runtime/src/address_space.c
# same for ds1_test_{gcc,clang}
build/w13-map-assets/dt1_test_gcc && build/w13-map-assets/dt1_test_clang
# -> "runtime dt1: PASS" (5 suites: rle, iso diamond, negative-y shift,
#    block-header pointers + tile find, every-byte truncation+garble fuzz)
build/w13-map-assets/ds1_test_gcc && build/w13-map-assets/ds1_test_clang
# -> "runtime ds1: PASS" (6 suites: v3, v9, v12+subst, v18, v7/v15, fuzz)
```

- Both compilers clean at `-Wall -Wextra -Werror`; repeat runs are
  byte-identical (gcc vs clang outputs `cmp`-equal).
- ASan+UBSan (`-fsanitize=address,undefined -fno-sanitize-recover=all`)
  builds of both tests pass, including the truncation-at-every-offset
  and garble-every-byte loops (leak detection on).
- Shared-rule integration: `make BUILD_DIR=build/w13-map-assets/mk
  runtime-module-dt1 runtime-module-ds1` -> `PASS runtime/dt1`,
  `PASS runtime/ds1`. `make runtime` picks both files up automatically
  (wildcard rule; no Makefile edit needed or made).

Real-data smokes (private, gitignored inputs under `build/assets/map/`,
outputs under `build/w13-map-assets/`; no game bytes tracked):

- `build/w13-map-assets/ds1_test_gcc build/assets/map/townN1.ds1` ->
  v18, 57x41, act=0, 8 refs, 2 walls, 1 floor, 41 objects, 5 npcs,
  6 streams, `layerhash=63df7e45`; repeated runs byte-identical.
- `.../dt1_test_gcc build/assets/map/floor.dt1` -> 7.6, 144 tiles,
  each 160x-128 orient 3, 25 blocks, 6400 px written per tile; hashes
  deterministic across runs; tile 0 rendered via `pal.dat` to
  `build/w13-map-assets/floor_tile0.png` (visually a correct isometric
  town floor wedge: rock on grass corners, palette applied).
- `fence.dt1` (31 tiles, left-wall orient 1 with negative-y overhang),
  `trees.dt1` (117 tiles), `objects.dt1` (91 tiles): all parse and
  decode deterministically (repeated runs `cmp`-equal).

## Known open questions (not blocking; policy owned above this layer)

1. **DS1 v18 act semantics.** References disagree whether the stored
   act of v18 files is 0-based or 1-based; `townN1.ds1` (Act I town)
   stores 0. The parser keeps the raw value (`d.act`) and applies no
   policy — consumers must decide. Escalated to root in the wave-13
   outbox.
2. **Orientation 16..19.** Some references treat DT1/DS1 orientation
   bytes 16..19 as "lower wall" variants of 1..3; stock 1.14 data
   observed here only uses 0..15. The package treats orientation as
   opaque data (no policy), which stays correct under either reading.
3. **`.tg1` names in DS1 file lists.** Presets reference tilesets as
   `.tg1` (tile groups); mapping `.tg1 -> .dt1` set membership is a
   DRLG/pipeline concern outside this package.
