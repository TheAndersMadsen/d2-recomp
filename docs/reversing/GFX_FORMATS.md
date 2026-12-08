# GFX Formats — DC6 / DCC / palette, decoder notes (M2/M3 render path)

Status: implemented + verified (agent gfx-formats). Decoders live in
`runtime/src/{dc6,dcc,d2pal}.c` with headers in `runtime/include/d2r/`.
Cross-check oracle: `tools/celview.py` (independent Python decoders + PNG
writer, stdlib only). This file is the distilled, implementation-matched
reference; the research base is `docs/research/formats.md` §1/§2/§5.

License note: derived from public format documentation and layout facts
studied in the GPL reference trees (`reference/opendiablo2-go`,
`reference/OpenD2`, both GPL-3.0). Facts only — no code copied.

---

## 1. Palette: `.dat` (raw) and `.pl2` (transforms)

### 1.1 `.dat` — 768 bytes, 256 × **B,G,R**

Byte order is BLUE first (unlike everything else in this format family):

```
entry i: byte[3i]=B  byte[3i+1]=G  byte[3i+2]=R
```

Loaded into `d2r_palette` (0xAABBGGRR, see `d2r/video_driver.h`) with
a = 255. Index 0 is the transparent slot at draw time (indexed surfaces
treat 0 as skip), alpha stays a palette-level no-op.

API: `d2r_pal_from_dat` / `d2r_pal_from_dat_file` (`d2r/d2pal.h`).

### 1.2 `.pl2` — transforms, fixed offsets, no header

Real files are **exactly 443,175 bytes** (`D2R_PL2_SIZE`) — the parser
rejects anything shorter. Layout (offsets verified against the real
`act1/Pal.PL2`):

| Offset  | Group                          | Count | Shape       |
|---------|--------------------------------|-------|-------------|
| 0x00000 | base palette                   | 256   | R,G,B,00    |
| 0x00400 | light-level variations         | 32    | 256-B LUT   |
| 0x02400 | inv-color variations           | 16    | 256-B LUT   |
| 0x03400 | selected-unit shift            | 1     | 256-B LUT   |
| 0x03500 | alpha blend 25%                | 256   | 256×256     |
| 0x13500 | alpha blend 50%                | 256   | 256×256     |
| 0x23500 | alpha blend 75%                | 256   | 256×256     |
| 0x33500 | screen / additive              | 256   | 256×256     |
| 0x43500 | multiplicative                 | 256   | 256×256     |
| 0x53500 | hue variations                 | 111   | 256-B LUT   |
| 0x5A400 | tone R / G / B                 | 3     | 256-B LUT   |
| 0x5A700 | unknown (unused)               | 14    | 256-B LUT   |
| 0x5B500 | max-component blend            | 256   | 256×256     |
| 0x6B500 | darken                         | 1     | 256-B LUT   |
| 0x6B600 | text colors                    | 13    | R,G,B       |
| 0x6B627 | text color shifts              | 13    | 256-B LUT   |

Notes:
- Base palette is **RGB** here (with a 0 pad byte) — the *opposite* byte
  order from `.dat`. This bites everyone once.
- The 256×256 tables are indexed `table[src][dst]` (one 256-byte row per
  source index, column = background pixel). This is the classic D2
  transparency blend: `out = blend50[sprite_idx][bg_idx]`.
- The 111 hue + 3 tones + 14 unknown LUTs occupy the same 128-LUT span
  OpenD2 groups as `pStates[128]`; OpenDiablo2's count (111) is the
  authoritative hue subgroup size.
- A transform is applied at draw time: `out_index = lut[src_index]`.
  Never applied to UI screens that carry their own palette.

API: `d2r_pl2_parse` (borrows the buffer), `d2r_pl2_lut`,
`d2r_pl2_blend_row`, `d2r_pl2_base_palette`.

---

## 2. DC6 — indexed RLE sprites

### 2.1 File layout

```
0x00  i32  version          (6 observed; opaque)
0x04  u32  flags            (1 = serialized CEL, 4 = 24-bit; opaque to us)
0x08  u32  encoding         (1|2 — both RLE-per-scanline in practice)
0x0C  4B   termination      (filler)
0x10  i32  directions
0x14  i32  frames_per_direction
0x18  u32  frame_pointer[D*F]   ABSOLUTE file offsets to frame headers
var   frames: 32-byte header + RLE data + 3-byte terminator
```

Frame header (all i32/u32 LE):

```
flipped, width, height, offset_x, offset_y, unknown, next_block, length
```

### 2.2 RLE

Per scanline: control byte `0x80` = end of line; `b & 0x80` = transparent
run of `b & 0x7F` (no payload); otherwise `b` = that many opaque palette
indices follow verbatim. **Scanlines are stored bottom-up** (last row
first) unless the frame header's `flipped` is 1, in which case top-down.
The Go reference ignores `flipped` entirely — real files use both.

### 2.3 The shared-frame-pointer trap

Frame pointers may **repeat** — sheet files point several frame slots at
one payload. The OpenDiablo2 reader ignores the table and walks frames
sequentially (works only because stock files are laid out in order);
D2CMP's `InitCellFile` seeks by pointer. Our decoder honors the table:
`d2r_dc6_parse` resolves every frame through `frame_pointers[i]`, and
duplicate pointers parse (and decode) the same bytes twice. The unit
test builds exactly that file shape (two headers, one payload, duplicate
pointer) and asserts both frames decode identically.

### 2.4 API + hardening

```c
int  d2r_dc6_parse(d2r_dc6 *out, const uint8_t *data, size_t len);
long d2r_dc6_decode_frame(const d2r_dc6 *d, uint32_t frame,
                          uint8_t *out_indices, size_t out_len); /* w*h, 0=transparent */
```

Every read is bounds-checked; truncated/garbled input returns
`D2R_DC6_ERR_*`, never crashes (fuzz: truncation at *every* byte offset +
per-byte garbling, ASan/UBSan clean). Scanlines that overflow the canvas
width are rejected (`D2R_DC6_ERR_OVERFLOW`).

---

## 3. DCC — bit-packed sprite animation

The hard one. Everything is bit-granular, LSB-first within bytes.

### 3.1 File header

```
u8  signature = 0x74
u8  version
u8  directions (1..64)
i32 frames_per_direction
i32 tag = 1
i32 total_size_coded        (decoded-size hint; informational only)
i32 direction_offset[dirs]  BYTE offsets; each becomes a bit offset ×8
```

### 3.2 Direction header (bit stream at `direction_offset*8`)

```
u32 out_size_coded
2b  compression flags      bit0: encoding-type/raw-pixel streams present
                           bit1: equal-cell stream present
7× 4b  indices into k_crazy = {0,1,2,4,6,8,10,12,14,16,20,24,26,28,30,32}
       -> bit widths for variable0/width/height/xoffset/yoffset/
          optional-bytes/coded-bytes
```

Then per frame (12–130 bits depending on the widths):

```
variable0 (var0b)  width (wb)  height (hb)
xoffset (xb, SIGNED)  yoffset (yb, SIGNED — anchors the BOTTOM row)
optional_bytes (ob)  coded_bytes (cb)  bottom_up (1 bit)
```

Frame box: `top = yoffset - height + 1`, `left = xoffset`. The direction
box is the union of frame boxes.

Stream sizes (20 bits each, only the groups the flags request): equal-cell
(flag&2), pixel-mask (always), encoding-type + raw-pixel-code (flag&1).
Then a **256-bit valid-palette bitmap**: bit i set → palette index i is in
use; the set indices are compacted into an ordered list and pixel codes
address that list (code k = k-th used palette index).

**Optional bytes and bottom-up frames do not occur in stock files** — we
return `D2R_DCC_ERR_UNSUPPORTED` (the Go reference panics; OpenD2's
non-Siramy path handles optional bytes by byte-aligning first, if we ever
need it).

### 3.3 Sub-stream split — bit phase is everything

After the palette bitmap, the five sub-streams sit **back to back on the
same bit continuum**. If the palette bitmap ends on byte 3 bit 6 and the
equal-cell stream is 20 bytes, the pixel-mask stream starts at byte 23,
bit 6. No byte alignment anywhere. The C decoder records absolute bit
positions:

```
ec  = base
pm  = ec  + equal_cells_decl
et  = pm  + pixel_mask_decl
rp  = et  + encoding_decl
pcd = rp  + raw_pixels_decl     (runs to the end of the file)
```

### 3.4 Cells

The direction box is tiled with 4×4 cells (grid `hcc = 1+(W-1)/4`,
`vcc = 1+(H-1)/4`). Each frame re-tiles ITS box to the same 4-px grid:
the first column/row is partial (`4 - (pos & 3)` wide/tall), the last
column/row absorbs the remainder. Cells are processed frame-major,
row-major within the frame. A cell's grid index is `(x/4) + (y/4)*hcc`
using its direction-relative offset — partial first cells round DOWN,
which is what keeps frames sharing grid state.

### 3.5 Pixel buffer (pass 1)

Per direction there is a growing list of pixel-buffer entries; each entry
holds 4 values (`val[0..3]`), one per cell pixel position in raster
order (mask bit 0 = top-left). Walk frames/cells:

- First touch of a grid cell (no entry yet): mask is implicitly `0xF`
  (all four slots new), **nothing read from any stream**.
- Seen cell: read 1 equal-cell bit (only if the equal-cell stream exists).
  Bit 1 = "same as last time" → no entry, skip. Bit 0 → read a 4-bit
  pixel mask.
- `nbits = popcount(mask)`. If `nbits > 0` and the encoding-type stream
  exists, read 1 encoding bit: 1 = raw 8-bit pixel values from the raw
  stream; 0 = displacement chains from the pixel-code stream.
- Displacement chain: start from the previous value (first chain starts
  at 0), read 4-bit displacements, `value += disp`, continue while
  `disp == 15`. If a chain's value equals the previous value, that slot
  is discarded (set 0) and decoding for the cell **stops early** — this
  is the encoder's terminator for unused slots.
- Entry fill walks set mask bits IN ORDER, assigning values in REVERSE
  chain order: lowest set mask bit gets the LAST value read. Unset mask
  bits inherit the corresponding slot from the cell's previous entry.
  Slots past the decoded count are 0 — which is how palette index
  `palette_list[0]` (often transparency) is encoded for free.
- After the whole walk, map raw codes → real palette indices
  (`val[k] = palette_list[val[k]]`). Do this ONCE, after everything —
  inheritance copies raw codes, mapping twice corrupts them.

### 3.6 Frame generation (pass 2)

Walk frames/cells again in lockstep with a cursor into the entry list:

- Entry matches this (frame, cell raster index) → decode: if
  `val[0] == val[1]` fill the cell uniformly (no pixel codes read);
  else each pixel reads `1` or `2` bits (`2` unless `val[1] == val[2]`)
  selecting `val[code]`, **from the same pixel-code stream** the chains
  came from (all pass-1 chains of all frames come first, then all
  pass-2 pixel codes of all frames).
- No matching entry (equal cell) → copy the cell's previous placement
  from the direction-level buffer if same size, else clear it.
  Remember each grid cell's last placement (x, y, w, h).
- After each frame, crop its box out of the direction buffer into the
  per-frame bitmap we expose.

### 3.7 Verification property

The original decoder asserts every declared sub-stream is consumed
**exactly** (`dcc_direction.go` `verify()`, cited in formats.md §2). We
expose that as data: `equal_cells_{decl,read}`, `pixel_mask_{decl,read}`,
`encoding_{decl,read}`, `raw_pixels_{decl,read}`, `pixel_code_read`, and
the `streams_exact` flag. On the real `BAHDBA1A1HTH.dcc` (Barbarian head,
16 directions × 12 frames) **all 16 directions decode with
`streams_exact = 1`** — the strongest single check that a decoder follows
the spec. Any tile-order or bit-order mistake breaks exactness
immediately.

### 3.8 API + hardening

```c
int d2r_dcc_parse(d2r_dcc *out, const uint8_t *data, size_t len);
int d2r_dcc_decode_direction(const d2r_dcc *d, uint32_t dir,
                             d2r_dcc_dir *out);   /* d2r_dcc_dir_free */
```

All bit reads bounds-checked with an overrun latch; absurd counts/boxes
rejected before allocation; palette codes range-checked before the map.
Truncation/garbling at every byte offset of a synthetic fixture + 300
random buffers: no crashes under ASan/UBSan.

---

## 4. Verification

```sh
make runtime                      # d2pal/dc6/dcc tests (synthetic, exact)
cc -std=c11 -O1 -g -fsanitize=address,undefined -Iruntime/include -o /tmp/t \
   runtime/src/dcc_test.c runtime/src/dcc.c runtime/src/address_space.c
/tmp/t                            # fuzz fixtures under sanitizers

# real assets (after tools/mpq.py extraction into build/assets):
build/dc6_test  FILE.dc6  pal.dat out.ppm [frame]
build/dcc_test  FILE.dcc  pal.dat out.ppm [dir]
build/d2pal_test pal.dat [pal.pl2]
python3 tools/celview.py dcc FILE.dcc --pal pal.dat --dir 0 --frame 0 \
        -o out.png --hash        # independent oracle; FNV-1a must match
python3 tools/celview.py ppm2png out.ppm out.png   # view the C output
```

Verified assets (1.14b LoD installer MPQs, rendered to
`build/assets/render/*.png` and eyeballed):

| Asset | Result |
|---|---|
| `ui\CURSOR\buysell.DC6` | 32×40 golden cursor, C hash = Python hash (4 frames) |
| `ui\FrontEnd\gameselectscreenEXP.dc6` | 256×256 tile ×12, C = Python, art matches the menu |
| `CHARS\BA\HD\BAHDBA1A1HTH.dcc` | 16 dir × 12 frames, `streams_exact=1` in C **and** Python, all frame hashes equal |
| `palette\ACT1\pal.dat` / `Pal.PL2` | 768 B / exactly 443 175 B, groups check out |

Rendered frames are visibly correct (golden hook cursor, fortress-vs-
stormy-sky menu tile with the "E" of the EXP lettering, Barbarian head
frames in three-quarter and side views).
