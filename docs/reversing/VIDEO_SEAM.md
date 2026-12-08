# VIDEO_SEAM.md — the D2Gfx render-driver table and our native driver

Status: v1 (2026-10-07), agent `video-seam`. Machine-readable table:
[`metadata/video/driver_table.toml`](../../metadata/video/driver_table.toml).
Code: `runtime/include/d2r/d2gfx_driver.h`, `runtime/src/d2gfx_driver.c`,
test `runtime/src/d2gfx_driver_test.c`. Slot names follow D2MOO's
`D2GraphicsInterfaceStrc` via the prior-art research
([`docs/research/prior-art/render-wrappers.md`](../research/prior-art/render-wrappers.md),
`metadata/prior-art/d2gfx_slots_community.toml`). Facts only: addresses,
offsets, argument roles. No game code is reproduced here or in the driver.

## 1. The seam

| fact | 1.14b value |
|---|---|
| active driver table pointer (`gpfnGraphics`) | `0x7C0D48` |
| per-video-mode table array, 8 dwords | `0x72C0D0` = {0, GDI `0x747E00`, 0, DDraw `0x72D8E8`, Glide `0x72D390`, 0 (OpenGL compiled out), D3D `0x747880`, 0} |
| selector | D2Gfx init `0x4F2870(hInstance, WndProc, mode, windowed)` (inline). A second reader, `0x4F25B0` (fastcall `ECX = mode` → `0x7C0D48`, 0 + "Unsupported video mode" for NULL), and the reset `0x4F25E0` (`0x7C0D48 = 0`) have no direct `call`/`jmp` references and are not in the lifted set |
| D2Gfx wrappers through `[0x7C0D48]` | `0x4F2610`–`0x4F3FB5`; all 69 references to `0x7C0D48` in the image lie in `0x4F25CC`–`0x4F3F9E` (the first two are `0x4F25B0`/`0x4F25E0` below) |
| D2Gfx settings / helpers handed to slot 1 | `0x72C098` (6 dwords) / `0x72C0B0` (7 fastcall pointers) |
| game mode selection | `0x401630` @ `0x4016A5`–`0x4016D5`: `-3dfx` → 4, else `-w` → 1, else `-d3d` → 6, else 3. Mode 5 is never produced. |

Init order inside `0x4F2870` (after `RegisterClassA`): `table =
[0x72C0D0 + 4·mode]` (NULL → "Unsupported video mode"), `0x7C0D48 = table`,
**slot 12** `SetOption(ECX=8, EDX=windowed)` (result ignored), **slot 0**
`Detect(ECX=hInstance)` (0 → error 1), mode < 4 clears
`bPerspectiveCapable` (`0x72C09C`), **slot 1** `Init(ECX=0x72C098,
EDX=0x72C0B0)`; on failure Detect + Init once more.

## 2. Calling convention and how it was derived

Every slot is MSVC `__fastcall`: arg 1 in ECX, arg 2 in EDX, the rest on the
stack, callee pops, result in EAX. Byte arguments travel in DL / the low
byte of a stack dword. Evidence, per slot:

1. **Wrapper side**: each `call/jmp [[0x7C0D48]+off]` site in `0x4F2600–
   0x4F4000`, its register loads and pushes read instruction by instruction
   (55 sites found by a scripted sweep, plus the slot 1 sites `0x4F29EE`/
   `0x4F2A38` and the slot 2 site `0x4F261E` read by hand: every slot has one).
   Nearly all wrappers are `__stdcall` shells forwarding (w1 → ECX, w2 →
   EDX, w3… → stack). Exceptions: slot 6 (`DL` byte), 26 (wrapper pushes
   0), 28 (copies 1 KiB to `0x7C1400`, NULL reuses it), 35 (skips when
   drawLines = 0), 36 (passes x + 2), 46/47 (skip unless x0 ≤ x1 and y0 ≤
   y1), 11 (also stores IsWindowed = !arg at `0x7C0D3C`), 50 (passes a
   pointer to its own varargs).
2. **Callee side**: `ret imm16` of all 216 implementations (54 slots × 4
   backends) and ECX/EDX read-before-write — **all four backends agree on
   every slot**, and agree with D2MOO's arities (research `stack_args_114b`).
3. **Semantics**: the GDI implementation of every slot read in full
   (pseudo-C + disassembly, kept in `build/` only); DirectDraw and Glide
   implementations read for the slots GDI stubs out.

Confidence per slot is in the TOML (`verified` 17, `high` 22, `medium` 9,
`low` 6).

## 3. Slot map

`pop` = callee-popped bytes. Native: **I** implemented natively,
**D** native slot forwarding to the same lifted functions the GDI driver
calls (against our framebuffer), **P** GDI-parity constant/no-op.

| # | name | ECX, EDX, stack | pop | ret | GDI behaviour / role | native |
|---|---|---|---|---|---|---|
| 0 | Detect | hInstance | 0 | BOOL | 1 | P |
| 1 | Init | settings*, helpers* | 0 | BOOL | keeps both pointers | I (+ clears bPerspectiveCapable) |
| 2 | Close | — | 0 | BOOL | release | I |
| 3 | CreateSurface | hwnd, resMode | 0 | BOOL | 8-bpp top-down DIB, helper0(bits, w, h, 0) | I |
| 4 | CloseSurface | — | 0 | BOOL | drop DIB, helper0(0,0,0,0) | I |
| 5 | PauseSurface | hwnd, resMode; winState | 4 | — | nonzero blocks StartDraw | I |
| 6 | StartDraw | bClear, r(DL); g, b | 8 | BOOL | 0 while paused; clear zeroes rows [0, h−47) | I |
| 7 | EndDraw | — | 0 | BOOL | | I |
| 8 | Blit (present) | — | 0 | BOOL | DIB colour table + StretchBlt to the client rect | I → `d2r_video_backend` |
| 9 | ChangeRes | hwnd, resMode | 0 | BOOL | helper0(0…), new DIB, helper0(bits…) | I |
| 10 | GetBackBuffer | dst | 0 | BOOL | w·h packed R,G,B through the palette | I |
| 11 | ActivateWindow | arg, !arg | 0 | BOOL | 0 | P |
| 12 | SetOption | id, value | 0 | BOOL | 0 | P |
| 13 | PlayCutscene | — | 0 | BOOL | 0 (mode 1: no cinematics) | P |
| 14 | OpenSmackCutscene | file, resMode; pfFrame | 4 | — | no-op | P |
| 15 | CheckCutScene | — | 0 | dword | 0 | P |
| 16–18 | Decode/Play/CloseSmacker | file, pBuf; ver / ctx / ctx | 4/0/0 | | SmackOpen/DoFrame/Close | I (fail = 0) |
| 19 | GetCacheResults | — | 0 | ptr | 0 | P |
| 20 | GetDimensions | int* w, int* h | 0 | — | | I |
| 21 | SetGlobalScale | factor | 0 | — | no-op | I (recorded) |
| 22 | SetGamma | gamma | 0 | — | no-op | I (recorded) |
| 23 | GammaCanBeControlled | — | 0 | BOOL | 0 | P |
| 24–27 | UpdatePerspective / PerspectiveTransform / …Scale / ClearScale | see TOML | 0/12/16/0 | — | no-op | P |
| 28 | SetPalette | PALETTEENTRY[256] | 0 | — | RGBQUAD table | I |
| 29 | SetPaletteTables | dword[0x48] | 0 | — | copy of 72 LUT pointers | I |
| 30 | SetAmbientColor | r, g; b | 4 | — | no-op | P |
| 31 | FloorTileDraw | tile, light; x, y, wx, wy, alpha, panels, data | 28 | — | tile check, helper3(tile, x−80 ∓ w/4, y, light) | D |
| 32 | CelFlatSpriteDraw | cel, x; y, gamma, mode, screenMode, pal | 20 | BOOL | = 33 without screenMode | D |
| 33 | CelDraw | cel, x; y, gamma, mode, pal | 16 | BOOL | box reject, D2CMP blit | D |
| 34 | CelDrawColor | cel, x; y, gamma, mode, palShift | 16 | BOOL | pal = tables[52 + shift] | D |
| 35 | CelDrawEx | cel, x; y, skipLines, drawLines, mode | 16 | — | D2CMP crop blit | D |
| 36 | CelDrawShadow | cel, x; y | 4 | — | D2CMP shadow blit, tables[0] if blended shadows | D |
| 37 | CelDrawHilight | cel, x; y, palIndex | 8 | — | no-op | P |
| 38 | CelDrawClipped | cel, x; y, {x0,x1,y0,y1}*, mode | 12 | — | clip → (x0', x1', skip, rows), crop blit | D (clip native) |
| 39 | TileDrawLit | tile, x; y, light*, panels | 12 | BOOL | per block: helper4(data, bx, by, &{l,r,r,l}) | D |
| 40 | TileDrawTrans | tile, x; y, light*, panels, alpha | 16 | BOOL | helper6(…, alpha) | D |
| 41 | ShadowTileDraw | tile, x; y, mode, panels | 12 | BOOL | helper5(…, 0xC0) or helper1 | D |
| 42 | UtilDiamond | RECT*, colour(DL) | 0 | — | 4 DDA lines between edge midpoints | I |
| 43 | UtilRect | RECT*, colour(DL) | 0 | — | 4 DDA lines | I |
| 44 | UtilFilledRect | RECT*, colour | 0 | — | clamp in place, fill | I |
| 45 | UtilPoint | POINT*, size(DL); colour | 4 | — | square of side 2·size−1 | I |
| 46 | DrawBox | x0, y0; x1, y1, colour, mode | 16 | — | LUT/solid fill | I |
| 47 | DrawBoxAlpha | x0, y0; x1, y1, colour, alpha | 16 | — | alpha → mode, then 46 | I |
| 48 | DrawLine | x0, y0; x1, y1, colour, alpha | 16 | — | Bresenham | I |
| 49 | ClearScreen | bPartial | 0 | — | zero all or rows [0, h−47) | I |
| 50 | OutputString | x, y; fmt, va | 8 | — | DrawTextA | I (counted, not drawn) |
| 51 | DebugDraw | light*, plLight*; x, y | 8 | — | no-op | P |
| 52 | DebugFillBackBuffer | x, y | 0 | — | `0x607D60(bits + y·w + x, w)` | D |
| 53 | ClearCaches | — | 0 | — | no-op | P |

Wrapper VAs per slot are in the TOML; the slot-11/44/45/52 wrappers
(`0x4F3000`, `0x4F38D0`, `0x4F38F0`, `0x4F3BB0`) exist but have no static
callers (research census). Correction to that research: slot 11 *does* have
a wrapper (`0x4F3000`); it is just uncalled.

### 3.1 Data the slots consume

* **Resolution codes** (slots 3, 9): 0 → 640×480, 3 → 1344×700, anything
  else → 800×600 (GDI). The GDI blit "row argument" `0x9821AC` equals the
  width; `0x9821A8` is 0.
* **Settings `0x72C098`** (research names): +0 bPerspectiveEnabled, +4
  bPerspectiveCapable, +8 bLowQuality, +0xC nGamma (155), +0x10 bVSync,
  +0x14 bBlendedShadows (GDI slots 36/41 read it).
* **Helpers `0x72C0B0`** (D2Gfx's software tile rasterizer; fastcall):
  +0 `0x4F6470` FillYBufferTable(bits, pitch; height, 0) pop 8; +4
  `0x4F54B0` DrawVisTile(data, x; y) pop 4; +0xC `0x4F61D0`
  FloorTileDraw(tile, x; y, light) pop 8; +0x10 `0x4F5730` TileDrawLit(data,
  x; y, quad*) pop 8; +0x14 `0x4F58E0` DrawBlendedVisTile(data, x; y, 0xC0)
  pop 8; +0x18 `0x4F5B10` DrawRoofTile(data, x; y, quad*, alpha) pop 12.
  Helper +8 is never called by the GDI driver.
* **Tile** (slots 39–41): +0x50 block count, +0x54 block array, 0x14 bytes
  per block: s16 x, s16 y, …, +0x10 block data. Visible window: x ∈ [−32,
  w) (panels 1: x < w − w/2; panels 2: x ≥ w/2 − 32), y ∈ [−32, h + 32).
  Light quad per block: bytes `light[4·c]`, `light[4·c + 4]` with
  c = (s16 x) >> 5, passed as {lo, hi, hi, lo} dwords.
* **Cel** (slots 32–38): the D2CMP getters take the dword at cel + 0x3C
  (current cell). Box test: left = x + xOff must be < w and left + width ≥ 0;
  bottom = y + yOff must be ≥ 0 and bottom − height < h (shadow: left is
  shifted by −height and only height/2 counts vertically).
* **Draw modes → LUT** (`0x6C9690` logic): mode 0/1/2 (TRANS25/50/75) →
  tables[2]/[1]/[0], 2-D `d = T[d·256 + c]`; 3 MODULATE → [65], 4 BURN →
  [66], 6 TRANSHIGHLIGHT → [67], 1-D `d = T[d]`; 5 NORMAL and 7 HIGHLIGHT
  solid (7 swaps the light table for [70]). Light: low byte of dwGamma,
  0xFF = none, else tables[3 + (intensity >> 3)].

## 4. Do the GDI cel slots rasterize or hand off? — they hand off

Answer to the research's open question: **the 1.14b GDI cel slots 32–36 and
38 draw no pixels themselves.** Each one calls D2CMP's cel validation
(`0x5FF440`, stdcall 3) and the cel getters (`0x600AC0/AF0/B20/B50`
width/height/xOff/yOff, stdcall 1) for a bounding-box reject, then hands the
DIB (`bits`, height, width) plus the chosen light/blend LUT pointers to a
lifted D2CMP blitter: `0x600670` (stdcall 11; slots 32–34), `0x600820`
(stdcall 13, with a horizontal span and skip/draw line counts; slots 35, 38)
or `0x600920` (stdcall 10, shadow; slot 36). Slot 37 is a stub. The tile
slots 31, 39–41 likewise only loop over blocks and call the D2Gfx helpers,
and slot 52 calls `0x607D60`. Pixel loops inside the GDI driver exist only in
the utility slots 42–49 (and the palette/present/back-buffer slots).

Consequence for the native driver: slots 31–41 and 52 forward to the same
lifted functions with **our** framebuffer; 42–49 are reimplemented natively.
No sprite decoding is duplicated, and pixel output of sprites/tiles is the
original software rasterizer's by construction.

## 5. The native driver

**Region** (`0x7F800000`, 1.125 MiB, in the gap between winshim's
VirtualAlloc top `0x7F000000` and the system region `0x7FF50000`):
`+0x0000` the 54-dword table, `+0x1000 + 16·slot` the native entry VAs
(marker "D2GN", slot; nothing executes there), `+0x10000` the 8-bit
framebuffer (≤ 1 MiB ≥ 1344×700). Guest code (D2CMP blitters, D2Gfx
helpers) writes the framebuffer directly.

**Binding**: each slot is a `d2r_fn` like a lifted function. `install`
merges the 54 entry VAs into a copy of the game's sorted target table and
installs it with `d2r_set_targets`, so the game's indirect calls through
`[[0x7C0D48]+N]` reach the natives via the ordinary `d2r_dispatch` path. A
native reads ECX/EDX and its stack dwords, returns with `ret imm16`
semantics (EIP ← return address, ESP += 4 + pop). Calls into guest code use
`d2r_call_guest` (ECX/EDX loaded first for fastcall helpers); structures
passed by pointer (light quad, UtilPoint rect) live on the guest stack below
the slot frame.

**Selection**: `d2r_d2gfx_install(mem, targets, n, D2R_D2GFX_MODES_DEFAULT)`
points `[0x72C0D0 + 4·1]` (GDI, what `-w` selects) **and** the free
OpenGL entry `[0x72C0D0 + 4·5]` (`0x72C0E4`, prior-art install point:
jaenster's D2OpenGL) at the native table. Nothing else changes, D2Gfx init
selects us itself. Mode 5 alone is not enough here because the game never
selects 5 (§1) and we do not patch lifted code; once a launcher-side mode
override exists, mode 5 works too — its side effects (CS_OWNDC, cursor
clamping for mode ≥ 4 in `0x4F7D30`/`0x464060`, perspective-capable left
set) are neutralised for perspective by slot 1 clearing settings +4.
`uninstall` restores the original entries and target table.

**Present**: `Blit` LUTs the framebuffer through the current palette with
`d2r_palette_apply_rect` (Mode A, VIDEO_ABI §3) into a host shadow, then
`create_surface` (on size change) → `set_palette` → `upload_indices`
(full frame) → `present` on the installed `d2r_video_backend` (SDL host or
mock). Solid fills use `d2r_raster_fill`.

**Deliberate GDI parity** (observable quirks kept): StartDraw/ClearScreen
keep the bottom 47 rows; UtilFilledRect clamps the caller's RECT in place to
`w−1`/`h−1` (last column/row never filled); DrawBox clamps to `w−1`/`h−1`;
DrawLine steps the minor axis only when `err > major`, so (2,3)→(12,8) ends
at (12,7); UtilRect/UtilDiamond use the 16.16 DDA with `n = ⌈length⌉`;
CreateSurface does not reset the present palette; StartDraw ignores the
clear colour.

**Deviations**: Smacker slots report failure (no decoder); OutputString is
counted, not drawn; gamma/scale are recorded, not applied (as GDI); modes
≥ 8 draw solid (GDI reads past its 8-entry mode table); the GDI fatal-error
asserts (inverted rects, panel position, empty clip) become `d2r_trap`.

## 6. Verify

```
make build/d2gfx_driver_test && ./build/d2gfx_driver_test     # 310 checks
./build/d2gfx_driver_test --abi                               # slot name pop/4 returns
```
The test selects the table through a fixture copy of `0x72C0D0` into
`0x7C0D48` like `0x4F2870`, runs SetOption/Detect/Init/CreateSurface, and
calls every one of the 54 slots through `d2r_dispatch` with real guest
stack frames, asserting the exact callee pop each time. Fakes registered at
the D2CMP and helper addresses record the marshaled arguments and paint
marker pixels into the bits/pitch/height they were handed; a capturing
backend checks the presented RGBA pixels and palette.

## 7. Open items

* Wire `d2r_d2gfx_install` into the boot probe once the boot reaches stage
  16 (proposal in the agent report).
* Bink/Smacker through slots 13–18 (FFmpeg), debug text rendering.
* Confirm on the real boot that the lifted D2CMP blitters accept a
  framebuffer outside the image (they take bits as an argument, so they
  should).
