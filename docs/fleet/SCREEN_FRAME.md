# SCREEN_FRAME — 800x600 view crop + RE-derived bottom bar (wave 44)
Owner: glm2-screen-frame. Over the LANDED postcard pipeline
(TOWN_POSTCARD.md; painter order map→shade→sprite→text→panels).
Upstream modules READ-ONLY; real bytes under build/ only.

## Part 1 — the crop (view-window convention)

The postcard frame is 1616x968 at view (-672,-64). The game screen is
an 800x600 window; per the map_compose convention a window at (x0,y0)
recomposes with view (-672+x0,-64+y0). Two pinned variants (LANE
POLICY — camera position is not in the preset bytes): A "centered"
(408,184), B "bottom-band" (0,368). For EVERY stage (map/shade/
sprite/text/occlusion/panels): crop(full_stage) == windowed_compose,
per-pixel — the whole 5-layer stack satisfies sub-region ==
full-then-crop on REAL bytes, edges clipped. Crop index/RGB/PPM FNVs
pinned; >=16 PPM probes read back per file; non-vacuity asserted
(windows differ; +1px shift differs).

## Part 2 — UI layout RE (1.14d Game.exe, data-verification scope)

| function | finding | confidence |
|---|---|---|
| FUN_0044ba20 | screen mode 2 -> DAT_0071146c=800, DAT_00711470=600 | HIGH (decompiled constants) |
| FUN_004f5160 | mode getter (DAT_007c8cb8); !=2 = 5-piece "Panel\CtrlPnl7" | HIGH |
| FUN_004983d0 | mode==2 branch @0x49850a loads "Panel\800CtrlPnl7" (str 0x6da010) into DAT_007bef74; 6 cells via FUN_004f6480 at x {0, W/2-235, W/2-107, W/2+21, W/2+149, W-117}, y {H-ESI, H,H,H,H, H-ESI} | HIGH on constants; ESI=untraced caller reg (see below) |
| FUN_00496f80 | health orb: Hlthmana f0 (80x80) bottom-anchor (0x1d, H-0xd); fill height = hp*0x50/max; overlap f0 glass (0x1c, H-5) | HIGH |
| FUN_00497110 | mana orb: Hlthmana f1 bottom-anchor (W-0x6f, H-0xd); overlap f1 glass (W-0x6e, H-9) | HIGH |
| FUN_00499040 | popbelt f0 at (W/2+0x15, H-0x29-0x20k), 3 flag rows | HIGH coords / MEDIUM rows |
| FUN_004977c0 | menubutton f0/1 at (W/2-8, H-0x10); hit [W/2-8,W/2+5]x[H-0x27,H-0xd] | HIGH |
| FUN_00499450 | panel dispatcher draw order: bar -> orb fills -> glass | HIGH (call order) |

ESI honesty: FUN_004983d0 subtracts a caller-register ESI from H for
the two endcap anchors; its source was not traced. ESI=0 is required
for bottom-flush endcaps and confirmed by the art: the real
800CtrlPnl7 frames (117x104, 128x55 x3, 86x55, 117x104, +1 spare
128x55) tile the anchors EXACTLY — 117+48+128+128+128+86+48+117 ==
800; the 80x80 orb art at y=587 fits the screen only drawn upward
(bottom-left anchors). d2data's ctrlpnl7.DC6 (6 frames, one 54x55)
is the 5-piece non-800 file: 117+48+128+128+54+48+117 == 640.

The test places the REAL 800CtrlPnl7/hlthmana/overlap art at these
coordinates on both crops (game draw order): composite == hand
recomposition (48,510 opaque writes), diffs inside the bar/orb rects,
the two 48px gaps (x [117,165) and [635,683)) keep world pixels.

## Pins (FNV-1a 32; gcc == clang; rerun-stable x2+)

crop A cefac3e9 / RGB 16d446fd / PPM 895bb0b1 || crop B 16bc098a /
59ae5c91 / f445624d || screen A f40a6226 / 3d808049 / 79ed744d ||
screen B 03b6dae7 / 147cfba1 / 39bdd9d5 || bar layer on 0x2A
32b96ea4 || decodes: 800CtrlPnl7 pieces bda72686, hlthmana fills
9f5c8c69, overlap glass 8ee2d86e || interlocks: town a700482d,
shade-L12 0f2b379a, unit 0ffbc399, postcard S2..S5 + RGB f9b5bd55,
menu/ctrl decodes 82c5ff85/b369fdbc, font16 6bf39c0a0a9010ff,
sel records 3404/3345/777/713.

## Evidence (build/glm2-screen-frame/, gitignored)

sandbox/ (cp --reflink=always clones + 3 DC6s extracted from
priv/game/1.14d d2exp/d2data via tools/mpq.py); run-002 gcc pinned /
run-003 clang / rerun gcc / run-san ASan+UBSan+leaks: authored 10,474
+ REAL 107,463 checks OK, all 4 PPMs byte-identical across runs;
PNG previews alongside.

## Honesty

Pixel truth is intra-pipeline (crop == windowed recompose of the
sibling-pinned postcard stages, PPM round-trips, probe read-backs) +
cross-lane pin interlocks — NOT vs the original renderer (no boot).
Window placement and ESI=0 are policy/reasoned defaults; the rest are decompiled facts cited by address.
