# Prior art: who already replaced Diablo II's render path

Status: v1 (2026-10-07), research agent `prior-art/render-wrappers`.
Consumer: the `video-seam` agent (driver table at **0x7C0D48**, per-mode
table array **0x72C0D0**, GDI table **0x747E00**, init **0x4F2870** in 1.14b;
see `docs/reversing/BOOT.md` §3.1, `docs/reversing/VIDEO_ABI.md`).
Machine-readable companion: `metadata/prior-art/d2gfx_slots_community.toml`
(one `[[slot]]` per table entry: D2MOO name, arity, 1.00 ordinal, 1.14b
wrapper(s), community name + 1.14d address, all four 1.14b backend VAs).

Rules followed: facts only (names, ordinals, addresses, enum values, struct
offsets) with attribution + license; no code copied from any project; no
Blizzard bytes. Clones are shallow (`reference/` or `/tmp`, never tracked).
Tags: `[V]` verified against our binaries this session (commands in §8);
`[C]` community claim, not re-verified; `[I]` inference.

## 0. TL;DR for video-seam

1. **The 54-slot table is a known struct.** D2MOO (MIT) names it
   `D2GraphicsInterfaceStrc` (pointer `gpGraphicsInterface`; Blizzard's own
   assert string in 1.00 D2gfx.dll calls it **`gpfnGraphics`**). All 54
   members are `__fastcall`. Every D2MOO prototype's arity matches the
   callee stack-pop we measured on the 1.14b GDI implementation for **all
   54 slots** `[V]` — the layout is unchanged from 1.00 through 1.10f to
   1.14b. Full table in §2.
2. **Two corrections to BOOT.md §3.1:** slot **12 is `SetOption(nOption,
   nValue)`** (called first by init; option 8 = windowed, 11 = contrast
   `[C]`; GDI's impl is `xor eax,eax; ret` `[V]`), not "set callbacks". The
   callback table at 0x7C11D4 arrives through slot **1 `Init(pSettings,
   pHelpers)`**: 0x4F2870 passes **&0x72C098** (`D2GfxSettingsStrc`, 1.14b
   defaults `{0,1,0,155,1,1}` = D2MOO's defaults) and **&0x72C0B0**
   (`D2GfxHelperStrc`, 7 `__fastcall` D2Gfx→driver helpers: 0x4F6470
   FillYBufferTable, 0x4F54B0 DrawVisTile, 0x4F5660 ?, 0x4F61D0
   FloorTileDraw, 0x4F5730 TileDrawLit, 0x4F58E0 DrawBlendedVisTile,
   0x4F5B10 DrawRoofTile) `[V]` addresses / `[C]` names. GDI calls
   `[[0x7C11D4]+0](bits, w, h)` = FillYBufferTable after CreateDIBSection.
   Slot 13 is `PlayCutscene()`/`BeginCutScene` (BOOL, no args), 14
   `OpenSmackCutscene(file, resMode, pfFrame)`, 15 `CheckCutScene()`.
3. **1.14d community addresses translate to 1.14b by a constant per block**
   `[V]`: the exported D2Gfx draw wrappers keep their order and sit
   **0x29E0–0x29F0** higher in 1.14d (e.g. DrawImage 1.14d 0x4F6480 ↔ 1.14b
   slot-33 wrapper 0x4F3AA0); D2Gfx globals sit **0x7F78** higher
   (VideoMode 0x7C8CB0 ↔ **0x7C0D38**, IsWindowed ↔ **0x7C0D3C**,
   ResolutionMode ↔ **0x7C0D40**, hWnd ↔ **0x7C0D44**, display/bit-block
   width/height 0x7C9138/C ↔ **0x7C11C0/C4**).
4. **Draw parameters:** `DrawMode` 0..7 = TRANS25, TRANS50, TRANS75,
   MODULATE, BURN, NORMAL, TRANSHIGHLIGHT, HIGHLIGHT (D2MOO). Cel draws take
   `(D2GfxDataStrc* cel, x, y, dwGamma, eDrawMode, palette|paletteShift)`;
   blending is table-driven through `D2PaletteTableStrc` (installed by slot
   29 `SetPaletteTables`) whose tables are the PL2 file (trans25/50/75,
   screen, luminance, 32 shadow + 16 light + 1 gamma levels, 13 standard
   shifts) — layout in §4.
5. **Not all pixel work lives in the backend:** in 1.00 every backend
   imports D2CMP cel ordinals (CelDraw 10033, CelGetWidth/Height/OffsetX/Y
   10037–10040, GetOrLoadSprite 10055, AllocTileEntry 10091; hardware ones
   also CelGetHardwareData/LRU callbacks 10043/10044/10076) `[V]` imports,
   names `[C]`; and in 1.14b the GDI tile slots (31, 39–41) call back into
   D2Gfx's software tile helpers via 0x7C11D4 `[V]`. Whether the GDI cel
   slots (32–38) rasterize themselves or delegate to D2CMP is **not yet
   verified** — check before deciding which slots a native driver must
   reimplement versus forward to lifted code.
6. **Prior art for the exact B13 approach exists:** jaenster's D2OpenGL
   installs a full replacement 54-slot table into the unused mode-5
   (OpenGL) selector entry on 1.10f–1.14d. In 1.14b that entry,
   **0x72C0E4**, is NULL (§1).

## 1. Projects surveyed

| Project | URL | License | D2 versions | Seam it takes | Relevance |
|---|---|---|---|---|---|
| **D2MOO** (Phrozen Keep) | github.com/ThePhrozenKeep/D2MOO `source/D2Gfx/` (HEAD 5596f5c, 2026-09-15) | **MIT** | 1.10f | Reimplements D2Gfx.dll; full `D2GraphicsInterfaceStrc` | **Primary source for slot names/signatures** |
| **D2DX** (bolrog) | github.com/bolrog/d2dx (v0.99.529, d95d19a, 2021-07-03) | GPL-3.0 | 1.09d, 1.10f, 1.12, 1.13c, 1.13d, 1.14d (rejects FileVersion 1.14.3.68 as "1.14b"; our 1.14b is **1.14.1.68** `[V]`, which it does not recognise at all) | `glide3x.dll` replacement + Detours on D2Gfx/D2Win/D2Client fns | Glide-call semantics, draw classification, 1.14d addresses |
| **D2GL** (bayaraa) | github.com/bayaraa/d2gl (919df35, 2024-01-13) | GPL-3.0 | 1.09d–1.14d (no 1.14b) | `glide3x.dll` **and** `ddraw.dll`; hooks 13 D2Gfx + 10 D2Win fns; byte patches | Largest 1.14d address table; DDraw interface subset |
| **SGD2FreeRes / SGD2MAPI** (Mir Drualga) | github.com/mir-diablo-ii-tools/SlashGaming-Diablo-II-API; fork d2resurgence/SGD2FreeRes-resurgence | AGPL-3.0 | 1.09d–1.14d; **only project with 1.14b patch sites** (backends) | Patches backend resolution vars (GDI/DDraw/D3D/Glide) | 1.14b/c/d backend resolution sites; D2 variable names |
| Sven's Glide3x wrapper | (closed freeware) | proprietary | all | `glide3x.dll` | 1.14b Glide loader was built against it (§5) |
| nGlide, dgVoodoo2 | zeus-software.com, dege.freeweb.hu | proprietary | all | `glide3x.dll` / ddraw | dgVoodoo: 1.14d Glide gamma was half → fixed by Dege (VOGONS 2016) |
| **cnc-ddraw** (FunkyFr3sh) | github.com/FunkyFr3sh/cnc-ddraw (279a057) | MIT | "Diablo 2"/LoD listed compatible | `ddraw.dll` (DirectDraw only) | No D2-specific code/ini; generic DDraw 8-bit path |
| **OpenD2** (eezstreet) | github.com/eezstreet/OpenD2 (`reference/OpenD2`, 0578244) | GPL-3.0 | 1.10 data | Clean-room engine, own `IRenderer` (GL 3.3) | PL2 layout (credited Necrolis), drawMode→GL blend guesses |
| **Riiablo** (collinsmith) | github.com/collinsmith/riiablo (`reference/riiablo`, 59aa8d5) | Apache-2.0 | 1.14 data | Clean-room Java/libGDX, palette shader | Palette-index shader + colormap packing design |
| **D2Ex2** (jankowskib) | github.com/jankowskib/D2Ex2 (4aa2418) | none stated (names only) | 1.11b, 1.13d | Hooks + own GDI/multires | `fnRendererCallbacks` slot names, `GFXSettings`/`GFXHelpers`, 1.13d D2Gfx RVAs |
| CE_Database (Phrozen Keep) | github.com/ThePhrozenKeep/CE_Database (fb7a2f4) | none stated | 1.10f | Export dictionaries | Every 1.10f D2gfx/backend export named; Blizzard beta `D2OpenGL.dll` exports `GraphicsInterface()` → `GFXINT*` |
| D2OpenGL / aether (jaenster) | github.com/jaenster/D2OpenGL (5269b38), jaenster/aether (969a8e1) | MIT for `slots.cpp`/`host`/`install`; **renderer/ is recovered Blizzard Mac code, unlicensed — facts only** | 1.10f, 1.13c, 1.13d, 1.14d | Installs a new driver table into the empty OpenGL (mode 5) selector slot | **Closest prior art to our B13 plan**; 1.14d selector 0x72DA80, GDI table 0x74C4A8, current 0x7C8CC0 |
| PlugY, BH, d2bs, d2lootfilter, Diablo-II-Address-Table | ChaosMarc/PlugY; planqi/slashdiablo-maphack; noah-/d2bs; dschu012/d2lootfilter; mir-diablo-ii-tools/Diablo-II-Address-Table | GPL-3 / AGPL-3 / none / MIT / Unlicense | 1.09–1.14d | Hack/mod pointer tables | Per-version D2Gfx/D2CMP ordinals (§6) |

None of them replaces the D2Gfx driver table directly at runtime: D2DX/D2GL/
dgVoodoo/nGlide/Sven sit *below* the Glide backend (slot impls unchanged,
API calls redirected), D2GL/cnc-ddraw also below DDraw, and D2DX/D2GL detour
the *D2Gfx exported wrappers* (= the functions that index `gpfnGraphics`)
for classification only. The one exception is **jaenster's D2OpenGL**,
which writes its own 54-slot table into the NULL OpenGL entry of the
per-mode selector (1.14d 0x72DA94; 1.13c/d DLL-name slot [5]) and launches
the game in mode 5 — i.e. exactly our B13 "table override" approach,
proven on 1.10f–1.14d (it also patches the game's mode-selection site,
1.14d 0x405CB3). Our 1.14b equivalent: selector **0x72C0D0** = {0,
0x747E00, 0, 0x72D8E8, 0x72D390, 0, 0x747880, 0}, so the OpenGL entry
**0x72C0E4** is free (NULL) and the GDI entry is 0x72C0D4 `[V]`. Side
effects of using mode 5 instead of 1 `[V]` from 0x4F2870: the window class
gets `CS_OWNDC` (style 0x20 only when mode == 5) and `bPerspectiveCapable`
stays set (cleared only for mode < 4).

## 2. Slot cross-reference (54 slots)

Columns: D2MOO member (MIT, 1.10f) with total arg count; `pop` = stack args
popped by the 1.14b GDI impl `[V]` (always = args−2, floor 0); the 1.00
D2gfx.dll ordinal that calls the slot `[V]` with its D2MOO 1.10f export name;
1.14b D2Gfx wrapper(s) `[V]`; community wrapper name + 1.14d VA (D2DX/D2GL/
SGD2MAPI) where one exists; GDI 1.14b impl (`stub` = trivial body `[V]`).

| # | off | D2MOO member (args) | pop | 1.00 ord → 1.10f export | 1.14b wrapper | community name (1.14d VA) | GDI impl |
|---|---|---|---|---|---|---|---|
| 0 | 0x00 | Detect(hInst) (1) | 0 | 10000 Initialize | 0x4F2870 | — | 0x6C8EC0 |
| 1 | 0x04 | Init(pSettings, pHelpers) (2) | 0 | 10000 Initialize | 0x4F2870 | — | 0x6C8ED0 |
| 2 | 0x08 | Close() | 0 | 10001 Release | 0x4F2610 | — | 0x6C8F10 |
| 3 | 0x0C | CreateSurface(hWnd, resMode) (2) | 0 | 10023 WINDOW_Create | 0x4F2BB0 | — | 0x6C9060 |
| 4 | 0x10 | CloseSurface() | 0 | 10024 WINDOW_Destroy | 0x4F2EB0 | — | 0x6C9140 |
| 5 | 0x14 | PauseSurface(hWnd, resMode, winState) (3) | 1 | 10026 WINDOW_GetState, 10033 EndCutScene | 0x4F3590 | — | 0x6C9180 |
| 6 | 0x18 | StartDraw(bClear, r, g, b) (4) | 2 | 10044 StartDraw | 0x4F36F0 | — | 0x6C91D0 |
| 7 | 0x1C | EndDraw() | 0 | 10045 EndScene | 0x4F37A0 | — | 0x6C9240 |
| 8 | 0x20 | Blit() — present | 0 | 10045 EndScene | 0x4F37A0 | — | 0x6C9280 |
| 9 | 0x24 | ChangeRes(hWnd, resMode) (2) | 0 | 10030 WINDOW_Resize | 0x4F3050 | — | 0x6C94F0 |
| 10 | 0x28 | GetBackBuffer(pBuffer) (1) | 0 | 10046 GetBackBuffer | 0x4F3860 | — | 0x6C9340 |
| 11 | 0x2C | ActivateWindow() | 0 | 10043 WINDOW_Activate | *(no caller)* | — | stub `xor eax,eax; ret` |
| 12 | 0x30 | **SetOption(nOption, nValue)** (2) | 0 | 10000, 10042 SetOption | 0x4F2840(j), 0x4F2870 | — | stub `xor eax,eax; ret` |
| 13 | 0x34 | PlayCutscene() | 0 | 10032 WINDOW_PlayCutscene | 0x4F3340(j) | — | stub `xor eax,eax; ret` |
| 14 | 0x38 | OpenSmackCutscene(file, resMode, pfFrame) (3) | 1 | 10034 OpenSmackCutscene | 0x4F3370 | — | stub `ret 4` |
| 15 | 0x3C | CheckCutScene() | 0 | 10035 CheckCutScene | 0x4F33B0(j) | — | stub `xor eax,eax; ret` |
| 16 | 0x40 | DecodeSmacker(file, pBuf, ver) (3) | 1 | 10036 DecodeSmacker | 0x4F33E0 | — | 0x6CAC40 |
| 17 | 0x44 | PlaySmacker(ctx) (1) | 0 | 10037 PlaySmacker | 0x4F3420 | — | 0x6CAE30 |
| 18 | 0x48 | CloseSmacker(ctx) (1) | 0 | 10038 CloseSmacker | 0x4F3460 | — | 0x6CAB80 |
| 19 | 0x4C | GetCacheResults() | 0 | 10021 GetCacheResults | 0x4F2820(j) | — | stub `xor eax,eax; ret` |
| 20 | 0x50 | GetDimensions(&w, &h) (2) | 0 | 10041 WINDOW_GetDimensions | 0x4F2F60 | — | 0x6C93D0 |
| 21 | 0x54 | SetGlobalScale(factor) (1) | 0 | 10059 SCALE_UpdateFactor, 10061 | 0x4F3BD0(j), 0x4F3C00(j) | — | stub `ret` |
| 22 | 0x58 | SetGamma(nGamma) (1) | 0 | 10018 SetGamma | 0x4F27D0 | — | stub `ret` |
| 23 | 0x5C | GammaCanBeControlled() | 0 | 10019 GammaCanBeControlled | 0x4F27F0(j) | — | stub `xor eax,eax; ret` |
| 24 | 0x60 | UpdatePerspective(sx, sy) (2) | 0 | 10064 SetPerspectiveScale | 0x4F3C80 | — | stub `ret` |
| 25 | 0x64 | PerspectiveTransform(x, y, bias, &dx, &dy) (5) | 3 | 10066 AdjustPerspectivePosition | 0x4F3D70 | — | stub `ret 12` |
| 26 | 0x68 | PerspectiveTransformScale(x, y, angle, &dx, &dy, order) (6) | 4 | 10067 ScalePerspectivePosition | 0x4F3DD0 | — | stub `ret 16` |
| 27 | 0x6C | PerspectiveClearScale() | 0 | 10068 SetDefaultFactorPerspectiveFactor | 0x4F3E40(j) | — | stub `ret` |
| 28 | 0x70 | SetPalette(PALETTEENTRY[256]) (1) | 0 | 10048 SetPalette | 0x4F39E0 | — | 0x6C93E0 |
| 29 | 0x74 | SetPaletteTables(D2PaletteTableStrc*) (1) | 0 | 10049 SetPaletteTables | 0x4F3A20 | — | 0x6C9440 |
| 30 | 0x78 | SetAmbientColor(r, g, b) (3) | 1 | 10050 SetAmbientColor | 0x4F3A40 | — | stub `ret 4` |
| 31 | 0x7C | FloorTileDraw(tile, light, x, y, wx, wy, alpha, panels, data) (9) | 7 | 10079 FloorTileDraw | 0x4F3EF0 | DrawGroundTile (0x4F68E0) | 0x6CAB10 |
| 32 | 0x80 | CelFlatSpriteDraw(cel, x, y, gamma, mode, screenMode, pal) (7) | 5 | 10071 CelFlatSpriteDraw | 0x4F3A60 | DrawPerspectiveImage (0x4F6450) | 0x6C9D50 |
| 33 | 0x84 | **CelDraw**(cel, x, y, gamma, mode, pal) (6) | 4 | 10072 CelDraw | 0x4F3AA0 | **DrawImage** / DrawCelContext (0x4F6480) | 0x6C9900 |
| 34 | 0x88 | CelDrawColor(cel, x, y, gamma, mode, palShift) (6) | 4 | 10073 CelDrawColor | 0x4F3AD0 | DrawShiftedImage (0x4F64B0) | 0x6C99E0 |
| 35 | 0x8C | CelDrawEx(cel, x, y, skipLines, drawLines, mode) (6) | 4 | 10074 CelDrawEx | 0x4F3B00 | DrawVerticalCropImage (0x4F64E0) | 0x6C9AE0 |
| 36 | 0x90 | CelDrawShadow(cel, x, y) (3) | 1 | 10075 CelDrawShadow | 0x4F3B60 | DrawShadow (0x4F6540) | 0x6C9C20 |
| 37 | 0x94 | CelDrawHilight(cel, x, y, palIndex) (4) | 2 | 10076 CelDrawHilight | 0x4F3B80 | DrawImageFast (0x4F6570) | stub `ret 8` |
| 38 | 0x98 | CelDrawClipped(cel, x, y, cropRect, mode) (5) | 3 | 10077 CelDrawClipped | 0x4F3B30 | DrawClippedImage (0x4F6510) | 0x6C9B90 |
| 39 | 0x9C | TileDrawLit(tile, x, y, light, panels) (5) | 3 | 10080 TileDrawLit | 0x4F3F30 | DrawWallTile (0x4F6920) | 0x6CA9F0 |
| 40 | 0xA0 | TileDrawTrans(tile, x, y, light, panels, alpha) (6) | 4 | 10081 TileDrawTrans | 0x4F3F60 | DrawTransWallTile (0x4F6950) | 0x6CA8D0 |
| 41 | 0xA4 | ShadowTileDraw(tile, x, y, mode, panels) (5) | 3 | 10082 ShadowTileDraw | 0x4F3F90 | DrawShadowTile (0x4F6980) | 0x6CA7B0 |
| 42 | 0xA8 | UtilDiamond(RECT*, palIndex) (2) | 0 | 10051 UtilDiamond | 0x4F3890 | — | 0x6CA3C0 |
| 43 | 0xAC | UtilRect(RECT*, palIndex) (2) | 0 | 10052 UtilRect | 0x4F38B0 | — | 0x6CA4A0 |
| 44 | 0xB0 | UtilFilledRect(RECT*, palIndex) (2) | 0 | 10053 UtilFilledRect | *(no caller)* | — | 0x6CA570 |
| 45 | 0xB4 | UtilPoint(POINT*, size, palIndex) (3) | 1 | 10054 UtilPoint | *(no caller)* | — | 0x6CA670 |
| 46 | 0xB8 | DrawBox(x0, y0, x1, y1, color, mode) (6) | 4 | 10055 DrawBox | 0x4F3910 | DrawSolidRectEx / DrawRectangle (0x4F6300) | 0x6C9EA0 |
| 47 | 0xBC | DrawBoxAlpha(x0, y0, x1, y1, color, alpha) (6) | 4 | 10056 DrawBoxAlpha | 0x4F3950 | — | 0x6CA040 |
| 48 | 0xC0 | DrawLine(x0, y0, x1, y1, color, alpha) (6) | 4 | 10057 DrawLine | 0x4F3990 | DrawLine (0x4F6380) | 0x6CA0C0 |
| 49 | 0xC4 | ClearScreen(bPartial) (1) | 0 | 10058 ClearScreen | 0x4F39C0 | ClearScreen (0x4F63B0) | 0x6CA710 |
| 50 | 0xC8 | OutputString(x, y, fmt, va) (4) | 2 | 10069 OutputString | 0x4F3EA0 | — | 0x6C9DB0 |
| 51 | 0xCC | DebugDraw(light, plLight, x, y) (4) | 2 | 10070 DebugDraw | 0x4F3EC0 | — | stub `ret 8` |
| 52 | 0xD0 | DebugFillBackBuffer(x, y) (2) | 0 | 10078 DebugFillBackBuffer | *(no caller)* | — | 0x6C9CF0 |
| 53 | 0xD4 | ClearCaches() | 0 | 10031 WINDOW_ClearCaches | 0x4F3330(j) | — | stub `ret` |

**Alternate names per slot** (D2Ex2 `fnRendererCallbacks` / jaenster
D2OpenGL+aether; full lists in the TOML `d2ex2_name`/`d2opengl_name`):
0 InitWindow/Initialize · 1 InitPerspective · 2 Release · 3 Init/CreateWindow
· 4 Shutdown/DestroyWindow · 5 EndCutscene · 6 BeginScene · 7 EndScene1 ·
8 EndScene2 (present) · 9 ResizeWin(dow) · 10 GetBackBuffer · 11
ActivateWindow · 12 SetOption · 13 BeginCutscene · 14 PlayCutscene · 15
CheckCutscene · 16–18 Decode/Play(er)/CloseSmacker · 19 GetRenderStat(istic)s
· 20 GetScreenSize · 21 SetScaleFactor/UpdateScaleFactor · 22 SetGamma · 23
CheckGamma · 24 SetPerspectiveScale · 25 AdjustPerspective(Position) · 26
ScalePerspectivePos · 27 SetDefaultPerspectiveFactor · 28 SetPalette · 29
SetPaletteTable · 30 SetGlobalLight · 31 DrawGroundTile · 32
DrawPerspectiveImage · 33 DrawImage · 34 DrawColouredImage/DrawShiftedImage ·
35 DrawVerticalCropImage · 36 DrawShadow(s) · 37 DrawImageFast · 38
DrawClippedImage · 39 DrawWallTile · 40 DrawRoofTile(D2Ex2)/DrawTransWallTile
· 41 DrawVisTile(D2Ex2)/DrawShadowTile · 42 DrawRect · 43 DrawRectEx · 44
DrawSolidRect · 45 DrawSquare/DrawSolidSquare · 46 DrawSolidRectEx · 47
DrawSolidRectAlpha · 48 DrawLine · 49 ClearScreen · 50 DrawString · 51
DrawLight · 52 DebugFillBackBuffer · 53 ClearCaches. Mac 1.14d driver
(D2OpenGL `slots.cpp`): Windows slots 0–10 = Mac 0–10, Windows 11–53 = Mac
14–56 (Mac 11–13 have no Windows equivalent). Conflicts: D2Ex2's names for
40/41 disagree with everyone else; D2MOO's 11 takes no args, D2OpenGL's
takes `BOOL bActive` (1.14b GDI impl is `xor eax,eax; ret`, so either fits).

Notes:
- `(j)` = the wrapper tail-jumps through the slot. "no caller" = no
  `[[0x7C0D48]+off]` site in the 1.14b P-code index (slots 11, 44, 45, 52 —
  their 1.10f exports had no 1.14 users after static linking) `[V]`.
- Exported-wrapper arg conventions (D2MOO/D2DX `[C]`): the D2Gfx exports are
  `__stdcall` and forward to the `__fastcall` slot, sometimes massaging args:
  `TEXTURE_CelDrawShadow` passes **x+2**; `CelDrawEx` returns early when
  `nDrawLines == 0`; `D2GFX_EndScene` = slot 7 then slot 8; 1.00
  `DrawBox`/`DrawBoxAlpha` skip the call unless `x0<=x1 && y0<=y1` `[V]`;
  1.00 perspective wrappers (24–27) assert `eDispType ∈ {GLIDE, OPENGL,
  RAVE, DIRECT3D}` and `gtGfxOptions.fPerspective` `[V]`.
- GDI/DDraw are software: perspective (24–27), gamma (22/23), ambient (30),
  global scale (21), cutscene (13–15) are stubs in GDI `[V]`. A native
  replacement can keep those as stubs for mode 1 parity.
- Second (driver-side) callback struct `D2GfxHelperStrc` (7 `__fastcall`,
  names `[C]` D2MOO/D2Ex2 `GFXHelpers`): +0 FillYBufferTable(bits, w, h, ?),
  +4 DrawVisTile, +8 ?, +0xC FloorTileDraw(tile, x, y, lightEx),
  +0x10 TileDrawLit, +0x14 DrawBlendedVisTile, +0x18 DrawRoofTile. 1.14b
  instance **0x72C0B0** = {0x4F6470, 0x4F54B0, 0x4F5660, 0x4F61D0,
  0x4F5730, 0x4F58E0, 0x4F5B10} `[V]`; the GDI backend keeps the pointer at
  0x7C11D4 and calls helpers 0,1,3,4,5,6 from 0x6C8F60, 0x6C9140, 0x6C94F0,
  0x6CA7B0, 0x6CA8D0, 0x6CA9F0, 0x6CAB10 `[V]` — i.e. **the GDI tile slots
  (31, 39–41) call back into D2Gfx's software tile rasterizer**. A native
  driver gets the same helpers through its own slot 1.
- `D2GfxSettingsStrc` (D2MOO/D2Ex2 `GFXSettings`, 0x18 bytes) — 1.14b
  instance **0x72C098** `[V]`: +0 bPerspectiveEnabled (0x72C098, toggled by
  0x4F2780), +4 bPerspectiveCapable (0x72C09C, cleared by init when mode < 4),
  +8 bLowQuality (0x72C0A0, `-lq` 0x4F2A90/0x4F27C0), +0xC nGamma (0x72C0A4,
  written by SetGamma wrapper 0x4F27D0), +0x10 bVSync (0x72C0A8, 0x4F2800),
  +0x14 bBlendedShadows (0x72C0AC, 0x4F27A0). Static defaults
  `{0, 1, 0, 155, 1, 1}` `[V]` = D2MOO defaults `[C]`. (1.14d: 0x72DA48…,
  helpers 0x72DA60 — delta 0x19B0, same as selector 0x72C0D0↔0x72DA80.)

## 3. D2Gfx front end: names, ordinals, globals

**Init sequence** (1.00 ordinal 10000 `[V]`, 1.14b 0x4F2870 `[V]`, D2MOO
`D2GFX_Initialize(hInst, wndProc, DisplayType, bWindowed)` `[C]`): register
class "Diablo II" → `table = modeTables[mode]` (1.00: `LoadLibrary` of
`{_,D2Gdi,_,D2DDraw,D2Glide,_,D2Direct3D,_}.dll` + `GetProcAddress(10000)`;
1.14b: static array 0x72C0D0) → **slot 12 SetOption** → **slot 0 Detect**
(0 ⇒ "Error 1 … run D2VidTst") → clear perspective-capable if mode < 4 →
**slot 1 Init** (1.14b retries Detect+Init once on failure).

`DisplayType` (D2MOO, matches 1.00 DLL table and the 1.14b mode array
`[V]`): 0 NONE, 1 GDI, 2 SOFTWARE, 3 DDRAW, 4 GLIDE, 5 OPENGL, 6 DIRECT3D,
7 RAVE. 1.00 error strings: 21 GDI, 22 DirectDraw, 23 Glide, 24 OpenGL,
25 Direct3D. `D2GameResolutionMode`: 0 = 640×480, 1 = 800×600.

**D2Gfx globals, 1.00 → 1.14b → 1.14d:**

| Meaning (source) | 1.00 D2gfx.dll | 1.14b `[V]`/`[I]` | 1.14d (SGD2MAPI/D2GL `[C]`) |
|---|---|---|---|
| hInstance | 0x6FABD220 | 0x7C0D30 `[V]` | — |
| WndProc | 0x6FABD224 | 0x7C0D34 `[V]` | — |
| VideoMode / eDispType | 0x6FABD228 | **0x7C0D38** `[V]` | 0x7C8CB0 |
| IsWindowedMode | 0x6FABD22C | **0x7C0D3C** `[V]` | 0x7C8CB4 |
| ResolutionMode | — | **0x7C0D40** `[V]` (written by create/resize) | 0x7C8CB8 |
| WindowHandle | 0x6FABD234 | **0x7C0D44** `[V]` (written by create, cleared by destroy; read by 0x4F2F50 = GetHwnd `[I]`) | 0x7C8CBC |
| gpfnGraphics (driver table) | 0x6FABD21C | **0x7C0D48** `[V]` | 0x7C8CC0 (aether `RENDERER_CurrentRenderedFunctions`) |
| per-mode table selector | DLL-name array 0x6FAAE1C4 | **0x72C0D0** `[V]` | 0x72DA80 (`RENDERER_RenderedFunctionsSelector`) |
| GDI driver table | D2Gdi 0x6F899030 | **0x747E00** `[V]` | 0x74C4A8 (`WindowedFunctionTable`) |
| gGfxSettings / gGfxHelpers | — | **0x72C098 / 0x72C0B0** `[V]` | 0x72DA48 / 0x72DA60 `[I]` |
| backend DisplayWidth/Height (GDI/DDraw "BitBlock", Glide/D3D "Display") | per-DLL | **0x7C11C0 / 0x7C11C4** `[V]` (BOOT.md) | 0x7C9138 / 0x7C913C |
| GDI CelDisplayLeft/Right | — | ? | 0x98A168 / 0x98A16C |
| D2Client screen width/height | — | ? | 0x71146C / 0x711470 |
| D2Client ScreenOpenMode (panel shift) | — | ? | 0x7A5210 |

The D2Gfx export ordinal map for 1.00 and 1.10f is identical (D2MOO def vs.
our 1.00 byte scan, all 54 slot-calling ordinals agree `[V]`). Later DLL
versions (1.11+) shuffled D2Gfx ordinals — see §6.

## 4. Cel / palette / blend parameters

- **`D2GfxDataStrc`** (the "CelContext", 0x48 bytes) — **layout changed
  after 1.10**: pCellFile is at +0x04 in 1.10f (D2MOO) but at **+0x34 in
  1.12+** (D2DX `D2Types.h`, BH, D2GL, D2Ex2), and 1.14d keeps the
  current cell / DC6 block at **+0x3C** (aether, D2DX) `[C]` — use the
  1.13/1.14 layout for 1.14b. D2MOO 1.10f layout for reference:
  +0 pCurrentCell, +4 pCellFile, +8 nFrame, +0xC nDirection,
  +0x10 nMaxDirections, +0x14 nMaxFrames, +0x18 fFlags, +0x1C fState,
  +0x1D nComponent, +0x20 nUnitType, +0x24 nUnitIndex, +0x28 nMode,
  +0x2C nOverlay, +0x30 token/component/armor/mode/hitclass (5×char[4]),
  +0x44 pName. Cell (`D2GfxCellStrc`): +0 bFlip, +4 w, +8 h, +0xC xOff,
  +0x10 yOff, +0x18 node, +0x1C length, +0x20 pixels.
- **`DrawMode`** (D2MOO; D2Ex2, d2lootfilter, SGD2MAPI agree on numbering):
  0 TRANS25, 1 TRANS50, 2 TRANS75, 3 MODULATE (D2Ex2 ALPHA_50_BRIGHT),
  4 BURN (D2Ex2 INVERTED, "makes image black"), 5 NORMAL, 6 TRANSHIGHLIGHT
  (d2lootfilter MOD2X_TRANS, "screen+transparent"), 7 HIGHLIGHT (MOD2X).
  Blizzard's own hardware mapping (recovered Mac 1.14d `OGL_SetDrawModeBlend`
  as described by D2OpenGL — facts only): 0/1/2 alpha blend at 0x40/0x80/0xC0,
  3 additive, 4 multiplicative, 5 and 7 blend off (7 uses a brightened
  texture variant), 6 alpha blend at 0xFF. OpenD2's GL mapping
  (guessed, GPL): 0–2 alpha blend, 3 `ONE, ONE_MINUS_SRC_COLOR`, 4
  `DST_COLOR, ONE_MINUS_SRC_ALPHA`, 5 default alpha, 6 `SRC_COLOR, ONE`.
  Glide reality (D2DX `[C]`): only four blend states are ever set — opaque
  (ONE,ZERO), alpha (SRC_ALPHA, 1-SRC_ALPHA), additive (ONE,ONE),
  multiplicative (ZERO, SRC_COLOR); trans levels come from vertex alpha.
- **`dwGamma`** on cel draws is a packed light DWORD: byte0 intensity,
  byte1 R, byte2 G, byte3 B (= `D2GfxLightStrc`; SGD2MAPI `bgrt_color`);
  the Mac renderer indexes `modulate[intensity][r/g/b]`; 0xFFFFFFFF is the
  common "full bright" value (D2GL). `nGlobalPaletteShift` (slot 34)
  indexes the 13 standard-shift tables (palette-table index 69
  `STANDARD_COLORS`, 70 `INDEX_REMAP` in the Mac code); D2CMP builds unit
  remaps via `D2CMPPalShiftGetTransform` (1.10 #10098); `pPalette` (slots 32/33) is a 256-byte index
  remap (unit colormap) or NULL; `nPaletteIndex` (slot 37) is a flat color.
- **`D2PaletteTableStrc`** (slot 29 arg, D2MOO `[C]`): transPalettes[3],
  shadowLightGammaPalettes[49], standardShiftPalettes[13], screen,
  luminance, darkBlend, darken, standardColors, 2 unknown, then
  `PALETTEENTRY datFilePalette[256]`.
- **PL2 file** (OpenD2 `Engine/Palette.hpp`, credited to Necrolis, GPL — facts
  only): +0 RGBA palette[256]; +0x400 shadows[32][256]; +0x2400 light[16][256];
  +0x3400 gamma[256]; +0x3500 trans25[256][256]; +0x13500 trans50;
  +0x23500 trans75; +0x33500 screen; +0x43500 luminance; +0x53500
  states[128][256]; +0x5B500 darkBlend[256][256]; +0x6B500 darken[256];
  +0x6B600 standardColors[13][3]; +0x6B627 standardShifts[13][256]. So the
  software blend for TRANSxx is `trans[src][dst]` 64 KB LUTs — a native
  GPU path needs a second 256×256 LUT texture per mode, or must reproduce
  them with exact arithmetic.
- **Riiablo** (Apache-2.0) design: shader samples a 256×1 palette and a
  256×N colormap; COF trans level 0/1/2 → 75/50/25 % alpha, 3/4/6 →
  luminosity blend (guess); packed colormap byte = `type<<5 | index`,
  0xFF = none.
- **Gamma**: D2Gfx default 155 (D2MOO); Glide path uses
  `guGammaCorrectionRGB` / `grLoadGammaTable` (256 entries, 8 bits);
  dgVoodoo found 1.14d's Glide gamma values were half of required (VOGONS).

## 5. Glide backend facts (for completeness; we run mode 1)

- **Exact Glide calls D2 makes** — 1.00 D2Glide.dll import table `[V]`, 36
  functions: grAlphaBlendFunction, grAlphaCombine, grBufferClear,
  grBufferSwap, grChromakeyMode, grChromakeyValue, grColorCombine,
  grColorMask, grConstantColorValue, grCoordinateSpace, grDepthMask,
  grDitherMode, grDrawLine, grDrawPoint, grDrawVertexArray,
  grDrawVertexArrayContiguous, grFinish, grGet, grGetString, grGlideInit,
  grGlideShutdown, grLfbLock, grLfbUnlock, grLoadGammaTable, grSstSelect,
  grSstWinClose, grSstWinOpen, grTexCombine, grTexDownloadMipMap,
  grTexDownloadTable, grTexFilterMode, grTexMaxAddress, grTexMinAddress,
  grTexSource, grVertexLayout, guGammaCorrectionRGB. D2DX/D2GL's "used"
  sets agree (+ grRenderBuffer, grErrorSetCallback, grFlush, grSelectContext,
  grViewport, grTexClampMode, grTexMipMapMode in later versions).
- 1.14b instead `GetProcAddress`es **89 undecorated** Glide3 names (whole
  API, `grAADrawTriangle`…`guGammaCorrectionRGB`) from `glide3x.dll` `[V]`;
  real glide3x.dll exports are `__stdcall`-decorated (`_grX@N`), which is
  why 1.14b's `-3dfx` only worked with Sven's wrapper (Dege, VOGONS
  p=511766, 2016; fixed in 1.14c) `[C]`.
- Semantics (D2DX `[C]`): textures are P_8 (0x5) ≤ 256×256, one TMU,
  palettes via `grTexDownloadTable(GR_TEXTABLE_PALETTE)` (≤ 14 distinct
  palettes seen); vertex stride 28 (xy @0, PARGB @8, st @16); only
  triangle strip/fan; chroma key always 255; `grSstWinOpen` res 0x7
  (640×480) / 0x8 (800×600); cutscenes via `grLfbLock` write-only 8888 at
  640×480.
- DirectDraw subset D2 uses (D2GL `[C]`): IDirectDraw QueryInterface,
  CreatePalette, CreateSurface, EnumDisplayModes, GetCaps,
  SetCooperativeLevel, SetDisplayMode, GetDeviceIdentifier; surface Blt,
  BltFast, Flip, GetAttachedSurface, GetPixelFormat, GetSurfaceDesc, Lock,
  SetPalette, Unlock; palette SetEntries.

## 6. Resolution mods and per-version ordinals

**D2Gfx draw-export ordinals across DLL versions** (`[C]`; sources: D2GL
`common.cpp`, D2DX `GameHelper.cpp`, PlugY `D2Funcs.h`, D2Ex2, BH, d2bs,
Diablo-II-Address-Table). 1.00 = 1.10 layout `[V]`. Slot = our table index.

| slot | export (1.10 CE/D2MOO name) | 1.10 | 1.11 | 1.11b | 1.12 | 1.13c | 1.13d | 1.14d VA | 1.14b wrapper `[V]` |
|---|---|---|---|---|---|---|---|---|---|
| 31 | DrawGroundTile / FloorTileDraw | 10079 | 10080 | 10082 | 10038 | 10076 | 10001 | 0x4F68E0 | 0x4F3EF0 |
| 32 | DrawPerspectiveImage / CelFlatSpriteDraw | 10071 | 10082 | 10047 | 10063 | 10016 | 10009 | 0x4F6450 | 0x4F3A60 |
| 33 | DrawImage / CelDraw | 10072 | 10047 | 10044 | 10024 | 10041 | 10042 | 0x4F6480 | 0x4F3AA0 |
| 34 | DrawShiftedImage / CelDrawColor | 10073 | 10079 | 10068 | 10044 | 10019 | 10067 | 0x4F64B0 | 0x4F3AD0 |
| 35 | DrawVerticalCropImage / CelDrawEx | 10074 | 10005 | 10009 | 10046 | 10074 | 10082 | 0x4F64E0 | 0x4F3B00 |
| 36 | DrawShadow / CelDrawShadow | 10075 | 10040 | 10032 | 10030 | 10011 | 10084 | 0x4F6540 | 0x4F3B60 |
| 37 | DrawImageFast / CelDrawHilight | 10076 | 10017 | 10075 | 10012 | 10046 | 10006 | 0x4F6570 | 0x4F3B80 |
| 38 | DrawClippedImage / CelDrawClipped (BH/d2bs: DrawAutomapCell) | 10077 | 10023 | 10005 | 10061 | 10079 | 10015 | 0x4F6510 | 0x4F3B30 |
| 39 | DrawWallTile / TileDrawLit | 10080 | 10065 | 10011 | 10014 | 10001 | 10081 | 0x4F6920 | 0x4F3F30 |
| 40 | DrawTransWallTile / TileDrawTrans | 10081 | 10035 | 10076 | 10075 | 10058 | 10040 | 0x4F6950 | 0x4F3F60 |
| 41 | DrawShadowTile / ShadowTileDraw | 10082 | 10012 | 10043 | 10042 | 10069 | 10060 | 0x4F6980 | 0x4F3F90 |
| 43 | DrawRectEx / UtilRect | 10052 | – | – | – | 10035 | – | 0x4F62A0 | 0x4F38B0 |
| 46 | DrawSolidRectEx / DrawBox (PlugY D2FillArea, SGD2MAPI DrawRectangle) | 10055 | 10028 | 10000 | 10062 | 10014 | 10028 | 0x4F6300 | 0x4F3910 |
| 47 | DrawSolidRectAlpha / DrawBoxAlpha | 10056 | – | – | – | – | – | 0x4F6340 | 0x4F3950 |
| 48 | DrawLine | 10057 | 10009 | 10001 | 10031 | 10010 | 10013 | 0x4F6380 | 0x4F3990 |
| 49 | ClearScreen | 10058 | 10067 | 10037 | 10047 | 10021 | 10010 | 0x4F63B0 | 0x4F39C0 |
| 10 | GetBackBuffer | 10046 | – | – | – | – | – | 0x4F6250 | 0x4F3860 |
| 20 | GetScreenSize(int*, int*) / WINDOW_GetDimensions | 10041 | – | – | – | 10080 | 10023 | 0x4F59B0 | 0x4F2F60 |

Non-slot D2Gfx exports useful to the seam (1.10 ordinal → 1.14d VA):
GetResolutionMode 10005 → 0x4F5160 (1.13c 10031, 1.13d 10012; BH calls it
"GetScreenSize" — name clash with #10041); GetWindow/GetHwnd 10027 →
0x4F59A0 (1.13c 10048, 1.13d 10007); Initialize 10000 → 0x4F52E0;
CreateWindow 10023 → 0x4F5610 (marked unconfirmed); GetModeParams
(resolution → w/h, non-exported) 0x4F5570. 1.14b equivalents by the
0x29E0–0x29F0 rule: GetHwnd ≈ 0x4F2F50 (reads 0x7C0D44 `[V]`),
Initialize = 0x4F2870 `[V]` (1.14d−1.14b = 0x2A70 here, so the delta is
not exact outside the draw block — verify each).

Conflicts flagged by the survey: BH 1.13d `DrawAutomapCell` = 10060
(others: 10015; D2GL gives 10060 to DrawShadowTile); `GetScreenSize`
names two different functions; resolution-mode enum differs (D2MOO 0 =
640×480, 1 = 800×600, 3 = 1344×700 vs. Address-Table 0 = 640, 1 = main
menu, 2 = 800, 3 = 1344×700).

D2CMP (cel API the backends import), 1.10 → 1.13c → 1.13d → 1.14d (D2OpenGL
host tables `[C]`): CelDraw 10033/10015/10001/0x6014C0; CelGetWidth
10037/…/0x6018C0; CelGetHeight 10038/…/0x6018F0; CelGetOffsetX
10039/…/0x601920; CelGetOffsetY 10040/…/0x601950; CelGetHardwareData
10043/…/0x601B10; CelSetHardwareFreeCallback 10044/…/0x601A30;
GetOrLoadSprite 10055/…/0x6001F0; AllocTileEntry 10091/…/0x5FDEA0;
SetLRUHardwareFreeCallback 10076/…/0x604A30. These are exactly the D2CMP
ordinals the 1.00 backends import (10033, 10037–10040, 10043/10044, 10055,
10076, 10091) `[V]` — the hardware backends cache decoded cels via
`CelGetHardwareData`/`SetLRUHardwareFreeCallback`.

**1.14b backend resolution patch sites** (SGD2FreeRes, AGPL `[C]`, Game.exe
offsets + 0x400000): D2Glide set-w/h stub 0x5079B0; D2DDraw bit-block w/h
0x50F35E–0x50F38C, cel display L/R 0x50FF20–0x50FF40, display w/h
0x50F393–0x50F3A1; D2Direct3D display w/h 0x6B62C8/0x6B62F6/0x6B6301;
**D2GDI bit-block w/h 0x6C8F8F–0x6C8FB8, cel display L/R
0x6C9710–0x6C9740**. No D2Gfx patch needed in 1.14b (1.14c/d patch
0x4F2B10 / 0x4F5570 "set display width/height"). 1.14b→1.14d offset
deltas differ per module (no single constant).

## 7. What applies to our 1.14b table (verdict)

| Fact | Applies to 0x747E00 / 0x7C0D48? | Evidence |
|---|---|---|
| 54 `__fastcall` slots, D2MOO names | **Yes**, all 54 | arity match on all four 1.14b backends `[V]` |
| Init = SetOption(12) → Detect(0) → Init(1) | **Yes** | 0x4F2870 decompile `[V]` |
| Present = EndDraw(7) + Blit(8) | **Yes** | 0x4F37A0 calls 7 then 8 `[V]` |
| Settings/helpers via Init(1) | **Yes**: &0x72C098 / &0x72C0B0; GDI keeps helpers at 0x7C11D4 | 0x4F2870 DATA refs + defaults `{0,1,0,155,1,1}` `[V]`; names D2MOO `[C]` |
| Table override in free selector slot (D2OpenGL) | **Yes**: 0x72C0E4 is NULL; 0x72C0D4 for mode-1 override | selector dump `[V]` |
| DrawMode / D2GfxDataStrc / PL2 tables | Yes (data formats unchanged since 1.00) | D2MOO/OpenD2 `[C]`; 1.14d D2DX uses same `[C]` |
| 1.14d addresses (D2DX/D2GL/SGD2MAPI) | Via deltas 0x29E0–0x29F0 (D2Gfx code), 0x7F78 (D2Gfx data) | 14 wrapper + 4 global pairs `[V]` |
| D2DX/D2GL hooks | **No** (both refuse/omit 1.14b) | source version tables `[C]` |

## 8. Verification commands

All run 2026-10-07 in this worktree; scripts under `/tmp/rw-scripts`
(stdlib Python PE parser — not tracked).

- 1.00 backend tables: each backend's ordinal 10000 is `mov eax, imm32; ret`
  → GDI 0x6F899030, Glide 0x6F881030, DDraw 0x6F8ED030, D3D 0x6F8B3030;
  each has exactly 54 code pointers before string data `[V]`.
- 1.00 ordinal → slot: byte scan of each D2gfx.dll export for
  `call/jmp [reg+disp]` after loading `[0x6FABD21C]`, cross-checked by Ghidra
  decompile of 22 exports (`/D2gfx.dll-dd4cf2`).
- 1.14b wrappers: `boot_trace.py func build/boot/index.json <va>` and a scan
  of every `callind`/`jmpind` of kind `table [[0x7C0D48]+off]` in
  `build/boot/index.json`.
- Arity: `ret imm16` of each 1.14b GDI/DDraw/Glide/D3D impl;
  `python3 -I /tmp/rw-scripts/gen_toml.py` asserts
  `stack_args == max(0, D2MOO_args − 2)` for all 54 slots (slot 5 by
  disassembly: reads `[esp+4]`, tail-jumps).
- 1.14b globals: Ghidra decompile of 0x4F2870; xrefs of 0x7C0D40/0x7C0D44.
- 1.14b settings/helpers: Ghidra xrefs of 0x72C098…0x72C0B0 (DATA refs from
  0x4F2870; writers 0x4F2780, 0x4F2A90/0x4F27C0, 0x4F27D0, 0x4F2800,
  0x4F27A0) and dword dump of 0x72C098 (13 words).
- 1.14b Glide names: `strings -a Game.exe | grep -c '^gr[A-Z]\|^gu[A-Z]'` →
  89, no `_gr…@N` forms; FileVersion resource = 1.14.1.68.

### 8a. TOML self-check (rerunnable; reads only our own 1.14b binary)

Save as any file outside the repo and run from the repo root with
`python3 -I <file>`. Expected output:
`slots 54 table entries checked 216 selector/settings/helpers OK`.

```python
import tomllib,struct
t=tomllib.load(open('metadata/prior-art/d2gfx_slots_community.toml','rb'))
b=open('priv/game/1.14b/PC/Game.exe','rb').read()
pe=struct.unpack_from('<I',b,0x3c)[0]; n=struct.unpack_from('<H',b,pe+6)[0]; so=pe+24+struct.unpack_from('<H',b,pe+20)[0]
S=[struct.unpack_from('<IIII',b,so+40*i+8) for i in range(n)]
def rd(va):
    r=va-0x400000
    for vs,vaa,rs,ra in S:
        if vaa<=r<vaa+max(vs,rs): return struct.unpack_from('<I',b,r-vaa+ra)[0]
ok=0
for s in t['slot']:
    for k,base in (('gdi_114b',0x747e00),('ddraw_114b',0x72d8e8),('glide_114b',0x72d390),('d3d_114b',0x747880)):
        assert rd(base+4*s['index'])==int(s[k],16),(s['index'],k); ok+=1
assert [rd(0x72c0d0+4*i) for i in range(8)]==[0,0x747e00,0,0x72d8e8,0x72d390,0,0x747880,0]
assert [rd(0x72c098+4*i) for i in range(6)]==[0,1,0,155,1,1]
assert [rd(0x72c0b0+4*i) for i in range(7)]==[0x4f6470,0x4f54b0,0x4f5660,0x4f61d0,0x4f5730,0x4f58e0,0x4f5b10]
print('slots',len(t['slot']),'table entries checked',ok,'selector/settings/helpers OK')
```
