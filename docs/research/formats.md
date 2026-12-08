# Diablo II File Formats — Loader Reference (Recomp Research)

Canonical binary-layout reference for our C decoders. Sources: OpenDiablo2 Go decoders
(`reference/opendiablo2-go/d2common/d2fileformats/`, GPL-3.0 — facts and cited line numbers, not code),
OpenD2 Engine (`reference/OpenD2/Engine/`, GPL-3.0), and public specs (URLs inline). MPQ container is out of
scope here: see `docs/research/mpq-notes.md`. All integers little-endian unless noted. Offsets are relative to
the structure start. "u16/i32" = unsigned/signed LE. No Blizzard bytes reproduced — layout facts only.

## 1. DC6 — indexed sprite frames (UI, animations, fonts-as-sheets)

Purpose: uncompressed-at-rest RLE **indexed-color** (8-bit palette) frames; the workhorse for every 2D image.
Splash for M2: `/data/global/ui/Loading/loadingscreen.dc6` (`d2fileformats/.../d2resource/resource_paths.go:13`).

| Off | Size | Field | Notes |
|----|----|----|----|
| 0x00 | i32 | Version | 6 observed; treat as opaque |
| 0x04 | u32 | Flags | 1 = serialized CEL, 4 = 24-bit (non-paletted, rare) |
| 0x08 | u32 | Encoding | 1 or 2; both RLE-per-scanline in practice |
| 0x0C | 4B | Termination | zero filler |
| 0x10 | i32 | Directions | animation direction count (1 for UI) |
| 0x14 | i32 | FramesPerDirection | |
| 0x18 | 4·(D·F) | FramePointer[] | u32 absolute offsets to each frame header |
| var | — | Frames | frame header + data, each frame ends in 3-byte terminator |

Frame header: i32 Flipped, i32 Width, i32 Height, i32 OffsetX, i32 OffsetY, u32 Unknown, u32 NextBlock,
u32 Length, then `Length` data bytes + 3-byte terminator
(`d2fileformats/d2dc6/dc6_frame_header.go`, `dc6.ksy`).

Encoding (per scanline, bottom-up): control byte `0x80` = end of scanline; `b & 0x80` = transparent run of
`b & 0x7F` (no payload); else `b` opaque pixels follow verbatim. Rows are written **bottom-up**: start at
`y = Height-1` and decrement (`dc6.go:216`, constants `dc6.go:8-9`).

Gotchas: the Go reader **ignores FramePointers and reads frames sequentially** (`dc6.go:123` `loadFrames`) —
fine for stock files, but our loader should honor pointers since D2CMP's `InitCellFile` seeks by them
(`OpenD2/Engine/DC6.cpp`); pointer tables may contain duplicates for shared frames. `NextBlock` also unused.
Opacity is implicit (palette index 0 = transparent in most palettes).

Minimal reader: header → pointer table → per frame: parse RLE to `Width*Height` index buffer (start at bottom
row) → upload as 8-bit texture, colorize with palette at draw time.

## 2. DCC — bit-packed compressed sprites (characters, monsters)

Purpose: highly compressed sprite animation; bit-level throughout. Implement **after** DC6 — needed for M3
world sprites, not for the splash.

| Off | Size | Field | Notes |
|----|----|----|----|
| 0 | u8 | Signature | must be 0x74 ('t') (`dcc.go:9,34`) |
| 1 | u8 | Version | |
| 2 | u8 | NumberOfDirections | typically 4/8/16/32/64 |
| 3 | i32 | FramesPerDirection | |
| 7 | i32 | Tag | must be 1 (`dcc.go:44`) |
| 11 | i32 | TotalSizeCoded | decoded-size hint; Go reads and discards (`dcc.go:47`) |
| 15 | i32·D | DirectionOffset[] | **byte** offsets; each becomes a bit offset ×8 (`dcc.go:10,62`) |

Per direction (bit stream, `dcc_direction.go:50-64`): u32 OutSizeCoded; 2-bit CompressionFlags; then seven
4-bit fields indexing `crazyBitTable {0,1,2,4,6,8,10,12,14,16,20,24,26,28,30,32}` → bit widths for
Variable0/Width/Height/XOffset/YOffset/OptionalData/CodedBytes. Per frame: Variable0, Width, Height, signed
XOffset/YOffset, OptionalBytes, CodedBytes, 1-bit bottom-up flag
(`dcc_direction_frame.go:30-43`). Optional bytes and bottom-up frames are **not implemented in the Go decoder
(it panics)** — stock files don't use them, bail loudly if seen (`dcc_direction.go:81`, `dcc_direction_frame.go:42`).
Then: 20-bit EqualCellsBitstreamSize (if flags&2), 20-bit PixelMaskBitstreamSize, and if flags&1 20-bit
EncodingType + 20-bit RawPixelCodes sizes; a 256-bit valid-palette bitmap (bit i set → index i used);
then the five sub-streams sit back-to-back **at the current bit offset** — sub-streams preserve bit-phase:
"if you are on byte 3 bit 6 … the next bitstream starts at byte 23, bit offset 6" (`dcc_direction.go:106-110`).
Direction pixel coding: 4×4-pixel cells; per cell a 4-bit pixel mask (popcount = values kept); values come
either as raw 8-bit (encodingType=1) or as a **4-bit displacement chain from the previous pixel value that
continues while displacement == 15** — this plus cross-frame EqualCell copies is the "compression"
(`dcc_direction.go:243-260`, buffer fill `fillPixelBuffer`). Direction↔render-angle mapping tables live in
`dcc_dir_lookup.go` (`Dir64ToDcc`, credited to Necrolis).

Gotchas: everything is bit-granular — do not byte-align between sub-streams; frames compose into a shared
direction bounding box via 4-px cell grid with corner-partial first cells (`recalculateCells`,
`dcc_direction_frame.go:49-77`); `verify()` asserts each sub-stream's declared size is consumed exactly —
use that as your unit test (`dcc_direction.go:340-359`).

Minimal reader: header → direction header(s) → frame boxes → split five sub-streams at bit offsets → build
cell grid → pixel buffer → per-frame blit. Output: one index buffer per (direction, frame).

## 3. DT1 — isometric tile graphics (floor/wall/roof tiles referenced by DS1s)

| Off | Size | Field | Notes |
|----|----|----|----|
| 0 | i32 | MajorVersion | must be 7 (`dt1.go:23,69`) |
| 4 | i32 | MinorVersion | must be 6 |
| 8 | 260B | unknown | skip (`numUnknownHeaderBytes`) |
| 0x114 | i32 | NumberOfTiles | |
| 0x118 | i32 | BodyPosition | absolute offset of tile headers |
| body | 96B·N | TileHeader[] | below |

Tile header (96 B): i32 Direction (orientation), i16 RoofHeight, u16 MaterialFlags
(other/water/wood/insideStone/outsideStone/dirt/sand/wood/lava/snow, `material.go`), i32 Height (**negative**
for floors — screen-space top), i32 Width (usually 160 floor / 96 wall), 4B skip, i32 Type, i32 Style,
i32 Sequence, i32 RarityFrameIndex, 4B skip, u8×25 SubTileFlags, 7B skip, i32 BlockHeaderPointer,
i32 BlockHeaderSize, i32 NumBlocks, 12B skip (`dt1.go:142-200`, `tile.go`).
SubTileFlags byte bits: 1 block-walk, 2 block-LOS, 4 block-jump, 8 block-player-walk, 32 block-light
(`subtile.go:46-56`). Block header (20 B): i16 X, i16 Y, 2B skip, u8 GridX, u8 GridY, i16 Format, i32 Length,
2B skip, i32 FileOffset — data at `BlockHeaderPointer + FileOffset` (`dt1.go:216-250`).

Encoding: Format 0 = RLE (pairs: skip, run; `(0,0)` = advance row; draw at `x+skip`, `run` bytes);
Format 1 = isometric: the block is **always 256 fixed pixels** (a 32×15 diamond wedge) decoded via
`xjump {14,12,10,8,6,4,2,0,2,4,6,8,10,12,14}` / `nbpix {4,8,…,32,…,4}` — 15 rows
(`gfx_decode.go:4,12-13`, flag mapping `block.go:22-29`). Decoded pixels index into the act palette.

Gotchas: Go rejects any version ≠ 7.6 — stock files are all 7.6 but modders ship others; treat mismatch as
warning, not error. Tile headers in the body can be fewer than NumTiles implies? No — but block headers for
all tiles are concatenated at each `BlockHeaderPointer` in **ascending pointer order** (see Marshal sorting,
`dt1.go:254-262`); don't assume per-tile adjacency. Tile count vs block counts differ per tile.

Minimal reader: validate 7.6 → tile headers → block headers + encoded data → decode both formats to a
160×(80|256)-ish index buffer → keep SubTileFlags for the walkability grid.

## 4. DS1 — map "stamps" (prebuilt level layouts, reference DT1s)

`i32 Version` (3–18 observed, `ds1_version.go`), then `i32 Width`, `i32 Height` — **stored values are N-1**;
the loader must do `width++/height++` (`ds1.go:92-93`). Remaining fields are version-gated
(`ds1_version.go:23-58`): Act (v8+), SubstitutionType (v10+), NUL-terminated reference-file list (v3+;
"references things that don't exist anymore" — vestigial, `ds1.go:227`; OpenD2 agrees, `DS1.hpp:53-55`),
8 unknown bytes (v9–13), wall count (v4+), floor count (v16+), layer streams, objects (v3+), substitution
groups (v12+ and type 1/2), NPC paths (>v14, actions >v15).

Layer streams: for each layer in schema order (walls+their orientation streams interleaved, then floors,
shadow, substitution), the whole grid is written **row-major, one u32 per tile, layer-major** (not
tile-major!). Max layers: 4 wall, 2 floor, 1 shadow, 1 substitution (`ds1_layers.go:3-6`). v<4 uses a fixed
5-stream schema (Wall1, Floor1, Orient1, Subst1, Shadow1). Wall/floor/shadow u32 bitfields (`tile.go:7-33`):
prop1 [0:8), sequence [8:14), unknown1 [14:20), style [20:26), unknown2 [26:31), hidden bit 31; orientation
streams keep type in the low byte, bits [8:32) = "zero" (`ds1.go:35-42`). Orientation values < v9 map through
`dirLookup` (`ds1.go:484-511`). Objects: i32 Type, ID, X, Y, Flags ×N; substitution groups: 5×i32
(tileX, tileY, width, height, unknown) (`ds1.go:285-340`). NPC paths reference objects **by matching X/Y**
(`ds1.go:418-434`); path points are i32 x,y (+i32 action when v>15).

The DS1's file list names the DT1s to load (stock lists live in the listfile as `data\global\tiles\…`).
Gotchas: height/width off-by-one breaks everything downstream; layer order per stream type; the Go code
caps Act at 5 with `Act+1` 0-basing (`ds1.go:76`).

Minimal reader: header + version gates → counts → layer streams into 4/2/1 grids of u32 → unpack bitfields →
resolve (orientation, style, sequence, prop1) → DT1 tile lookup. Objects/NPC paths can wait.

## 5. PL2 — palette + transforms; DAT — raw palette

`.dat` = 768 bytes, 256 × **B,G,R** triplets — note byte order is BGR (`d2dat/dat.go:8-22`).
Paths: `/data/global/palette/{act1..endgame,menu0-4,loading,trademark,units}/pal.dat`
(`d2resource/resource_paths.go:464-483`). PL2 = same-path `Pal.pl2` transforms
(`resource_paths.go:487+`).

PL2 layout (`d2pl2/pl2.go:11-31`; section order per `OpenD2/Engine/Palette.hpp:30-44`): 1024-byte base
palette (256×R,G,B,0), then 256-byte index-transform tables: 32 light-level, 16 inv-color, 1 selected-unit
shift, **3×256 alpha-blend** (25%/50%/75%), 256 screen/additive, 256 multiplicative, 111 hue (per-variant
light radii), 3 tone tables (R/G/B), 14 unknown, 256 max-component blend, 1 darken, then 13×3-byte 24-bit
text colors + 13 transforms. Total 1727 transforms ≈ 443 KB. A transform is a 256-entry LUT: draw-time
`out[i] = transform[src_index]`.

Gotchas: Go reads it as one packed struct via `restruct` — in C just define arrays of 256-byte LUTs;
HueVariations is 111 not 128 (128 only in OpenD2's "States" grouping of a different slice — Go
`pl2.go:25` vs `Palette.hpp:39`); the PL2 count and order is fixed, no header. Never applied to
UI screens that use their own palette (menu0-4 vs act palettes are separate .dat files).

Minimal reader: load .dat (768 B) → load .pl2 as flat LUT array at fixed offsets → implement 50% alpha-blend
LUT first (lighting radius uses it at M3+).

## 6. TBL — two distinct formats: string tables and font tables

**String `.tbl`** (`data\local\lng\*\*.tbl`, e.g. `string.tbl`, `expansionstring.tbl`):
Header 21 B (`OpenD2/Engine/TBL_Text.hpp:17-26`): u16 CRC, u16 NodesNumber (indices count), u32
HashTableSize, u8 Version, u32 DataStartOffset, u32 HashMaxTries, u32 FileSize. Then u16 Indices[NodesNumber],
then HashTableSize × 17-byte nodes: u8 Active, u16 Index, u32 HashValue, u32 KeyOffset, u32 ValueOffset,
u16 ValueLength — **offsets are absolute file offsets**. Lookup by hashing the key (Phrozen Keep hash,
collision-probe ≤ HashMaxTries; cite https://d2mods.info/forum/viewtopic.php?p=202077#p202077).
Gotchas: ValueLength **includes** the NUL — read `length-1` (`d2tbl/text_dictionary.go:68`); keys `x`/`X`
mean "unnamed" and are addressed as `#<index>` (`text_dictionary.go:92-94`); duplicate keys are ignored
(first wins). Minimal reader: header → nodes → for key lookups implement the hash; for bulk loading just
walk active nodes.

**Font `.tbl`** (`data\local\font\*\*.tbl`, glyph metrics paired with a DC6 sheet): signature `"Woo!\x01"`
(`d2font/font.go:15`), 7 unknown bytes (12-byte header total), then 14-byte records: u16 codepoint, u8 pad,
u8 width, u8 height, 3+4 unknown (`font.go:149-165`, `font_glyph.go`). Records map rune → DC6 frame +
advance width.

## 7. Data tables — .txt → .bin compilation

`data\global\excel\*.txt` are tab-separated with a column-name row (and a second `spots`/type row in some
tables); the Go reader treats them as TSV and **skips rows whose first cell is "Expansion"** — LoD tables
carry classic rows inline (`d2txt/data_dictionary.go:35-41`). **Wave-44 census correction:** the 62
revert-named 1.14b-patch tables have **no "Expansion" row at all** (row 2 is real data in every one —
docs/fleet/TXT_CENSUS.md); the Go skip is LoD-1.09-era lore, not universal. The game never ships .bin in MPQs: D2Common
parses the txt, compiles fixed-size records, and **writes a .bin cache back to disk next to the save game
data dir** (the `bWriteBinFiles` flag; `docs/research/d2-binary-anatomy.md` §6,
layout refs http://www.d2mods.info/forum/viewtopic.php?t=46229, struct dump
https://d2mods.info/forum/viewtopic.php?t=62014).

Bin layout (empirical, per-table record layout fixed by the exe's internal column schema): u16 record count,
u16 record length ÷ 4, then N fixed-size records; string columns are stored as u32 offsets into a string pool
**Wave-44 correction (glm2-txt-bin-structs + astra-d2common-schema): the
original u16 lore is wrong on both counts. Across 36 real 1.14b payloads:
u16[1] is always 0 — because the count field is 32-bit (u32 record count,
often N−1 in shipped bins; the exe's schema compiler @ Game.exe 0x006122F0
drives it, see docs/fleet/D2COMMON_SCHEMA.md — recovered schemas now
VALIDATED 36/36 against derived sizes, 1,628 field descriptors). String
columns are not always u32 pool offsets either (4 bins are bare u16
row-index arrays, 4 inline char[4] ASCII). The recovered per-table schemas
in D2COMMON_SCHEMA.md supersede the empirical maps as ground truth.**
at end-of-file; the per-table column types (i32 vs u8 vs bool vs string-pool offset vs float) come from the
game's own compiler tables, **not** from the txt headers — so our port must define one C struct per table
(what D2MOO does; https://github.com/ThePhrozenKeep/D2MOO, MIT). All compiled tables are registered into
**`sgptDataTables`** (1.13d RVA 0xA33F0), one struct of pointer/count pairs every table consumer goes
through — see `docs/research/d2-binary-anatomy.md` §6 and `docs/research/d2-binary-anatomy.md` §5 for the
signature sources; our recomp reproduces that struct so lifted D2Client/D2Game code sees familiar pointers.

Priority tables for M3: `levels.txt` (level defs + DT1/DS1 lists), `levels.txt`-adjacent `lvlprest.txt`/
`lvltypes.txt`, `monstats.txt` (+`monstats2.txt`, `monpreset.txt` for autospawn), `items.txt` +
`itemstatcost.txt` (needed before .d2s stats/ops), `magicprefix.txt`/`magicsuffix.txt`, `weapons.txt`/
`armor.txt`/`misc.txt`, `skills.txt`/`missiles.txt`, `experience.txt`, `charstats.txt`.

Minimal reader: TSV parse with column-name map (`data_dictionary.go:15-33`) → per-table struct → count/pointer
pair appended to our sgptDataTables equivalent → optionally emit .bin caches for byte-compat with the
original.

## 8. .d2s — savegames (M5; format facts now, code later)

Header 765 bytes (https://github.com/krisives/d2s-format, cross-checked `docs/research/d2-binary-anatomy.md` §6):
u32 magic 0xAA55AA55 @0x00; u32 version @0x08 — **0x60 (96) for 1.10+** (71 = 1.00–1.06, 87/89 = 1.07/1.08,
92 = 1.09); u32 file size @0x04; **u32 checksum @0x0C**; u32 active weapon @0x10; char name 16 B @0x14
(NUL-padded ASCII); status u8 @0x24 (bit2 hardcore, bit3 died, bit5 expansion); progression u8 @0x25;
class u8 @0x28; level u8 @0x2B; time u32 @0x30; hotkeys 64 B @0x38; skill L/R mouse @0x78–0x87; menu
appearance 32 B @0x88; difficulty 3 B @0xA8 (per-byte bitfield: act = bits 0-2, "active" bit 7); mapID u32
@0xAB; merc fields @0xB1–0xC2; dead-merc/quest junk to 0x14F; quests 298 B @0x14F (3 difficulty blocks at
345/441/537); waypoints "WS" + 81 B @0x279 (three 24-byte per-difficulty structures, 5-byte enable bitfield,
act I town always set); NPC records @0x2CA.

Body after header: stats bit-stream (preceded by `gf` magic, u16 attribute count; each attribute = **9-bit
stat ID** (IDs = `itemstatcost.txt` ID column) + value of `Save Bits` width), then items `JM` + u16 count +
bit-packed item headers (identified/socketed/ear/compact/ethereal/personalized bits, position, quality,
mods as 9-bit ID + Save Bits payload, terminated by ID 0x1FF), hireling item list `jf`
(https://github.com/krisives/d2s-format#stats, #items).

Checksum: zero bytes 0x0C–0x0F, then `sum = (sum << 1) + byte` over the whole file (u32 wrap), store result
— it is a rotate-left sum, **not** an additive sum (`krisives/d2s-format#checksum`; Go impl
https://github.com/gucio321/d2d2s `pkg/d2s/d2s.go` `CalculateChecksum`). Game refuses to load on mismatch;
recompute must be byte-exact.

Minimal reader: validate magic/version 0x60/size/checksum → parse fixed header fields → bit-walk stats until
count → parse JM item tree. Writer: mirror exactly, else original game rejects our saves.

## 9. Other extensions

`.wig`/`.svt`: not present in any open decoder here and undocumented in community literature — treat as
tool-internal leftovers; no loader planned. COF/animation skeletons and .D2S-adjacent `.ma*`/`.pa*` files
are separate research; ANIMDATA.D2 and COF formats live in `d2animdata`/`d2cof` packages
(`d2fileformats/d2animdata`, `d2cof`) — defer until M3 combat.

## 10. Loader priority order (maps to `docs/ROADMAP.md`)

| # | Decoder(s) | Unlocks | Milestone |
|---|---|---|---|
| 1 | MPQ reader (see `docs/research/mpq-notes.md`) | everything else | M1/M2 |
| 2 | DAT palette + DC6 | trademark/loading splash, menu bg | **M2** splash renders |
| 3 | PL2 | correct in-game colors/lighting LUTs | M2→M3 bridge |
| 4 | TBL (string) + font .tbl + DC6 font sheets | all menu/UI text | M2→M3 |
| 5 | txt→bin tables + sgptDataTables skeleton | D2Common data layer comes alive | **M3** |
| 6 | DT1 (+subtile flags) | tile graphics exist | **M3** |
| 7 | DS1 (+version gates) | Rogue Encampment layout, walk grid | **M3** town walk |
| 8 | DCC | character/monster sprites animate | M3→M4 |
| 9 | .d2s | save/load | **M5** |
| 10 | COF/ANIMDATA | real animation blending | M4+ polish |

Evidence anchors: splash path + palette paths (`d2resource/resource_paths.go:13,464-490`); DC6
`d2fileformats/d2dc6/dc6.go`; DCC `d2fileformats/d2dcc/dcc.go`; DT1 `d2fileformats/d2dt1/dt1.go`;
DS1 `d2fileformats/d2ds1/ds1.go`; PL2 `d2fileformats/d2pl2/pl2.go` + `OpenD2/Engine/Palette.hpp`;
TBL `d2fileformats/d2tbl/text_dictionary.go` + `OpenD2/Engine/TBL_Text.hpp`; d2s
https://github.com/krisives/d2s-format.
