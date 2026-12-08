# glm2-screen-frame — lane status (wave 44)

Owner: glm2-screen-frame (flash, bench #18). Screen-frame lane: real
800x600 view crop + RE-derived bottom-bar layout over the LANDED
postcard pipeline; postcard/map_compose/raster/dc6/etc all READ-ONLY;
no git writes, no boot, no Blizzard bytes in tracked files (real bytes
only under build/glm2-screen-frame/, gitignored).

## Delivered

`tests/glm_wave2/screen_frame_test.c` — authored suite (10,474 checks)
+ opt-in REAL smoke (107,463 checks) over the lane's sandbox staging:

- Part 1 (VIEW CROP): the postcard pipeline rebuilt in-process with
  sibling pin interlocks (town a700482d, shade-L12 0f2b379a, unit
  0ffbc399, S2..S5 + RGB f9b5bd55); TWO pinned 800x600 window
  variants (A "centered" (408,184), B "bottom-band" (0,368), LANE
  POLICY); for EVERY pipeline stage crop(full) == windowed_compose
  per-pixel (memcmp) — the 5-layer stack satisfies sub-region ==
  full-then-crop on REAL bytes incl. edge clipping; crop index/RGB/
  PPM FNVs pinned; >=16 PPM probes read back per file; non-vacuity
  (windows differ; +1px shift differs).
- Part 2 (UI LAYOUT RE): the 1.14d Game.exe layout constants
  recovered with HIGH confidence via the Ghidra skill (data-
  verification scope; full table in docs/fleet/SCREEN_FRAME.md):
  mode 2 == 800x600 (FUN_0044ba20), bottom bar = 6 "Panel\800CtrlPnl7"
  cells at x {0, W/2-235, W/2-107, W/2+21, W/2+149, W-117} /
  y {H-ESI, H x4, H-ESI} (FUN_004983d0), health/mana orb fills
  (80x80 Hlthmana f0/f1) bottom-anchored (0x1d, H-0xd) / (W-0x6f,
  H-0xd) with overlap glass (FUN_00496f80/FUN_00497110), popbelt and
  menubutton sites, game draw order bar -> fills -> glass
  (FUN_00499450). The REAL 800CtrlPnl7/hlthmana/overlap art is placed
  at these coordinates on both crops: composite == hand recomposition
  (48,510 opaque writes), diffs contained in the bar/orb rects, the
  two 48px gaps keep world pixels. Art cross-check: the measured
  frame sizes tile the RE anchors exactly (117+48+128+128+128+86+48
  +117 == 800). Honest residual: FUN_004983d0's ESI (endcap y-shift)
  is an untraced caller register; ESI=0 is the reasoned default
  (required for bottom-flush endcaps, confirmed by tiling).
- Authored tier: crop helper vs hand bytes; shifted production blit
  == full-then-crop over 5 clip cases; RE rect table + tiling + orb
  containment; synthetic bar draw == hand loops; PPM round-trip +
  probes.

`docs/fleet/SCREEN_FRAME.md` — pipeline, RE table (function address /
constant / confidence), ESI honesty, pins, evidence (70 lines).

## Real composition (build/glm2-screen-frame/)

sandbox/ via cp --reflink=always (postcard staging clone + 800CtrlPnl7.DC6
extracted from d2exp.mpq, hlthmana/overlap.DC6 from d2data.mpq via
tools/mpq.py). Screens: 800x600 crops + the RE bar — screen A index
f40a6226 / RGB 3d808049 / PPM 79ed744d; screen B 03b6dae7 / 147cfba1 /
39bdd9d5; crop pins cefac3e9 / 16bc098a; bar-layer pin 32b96ea4;
decode-chain pins bda72686 / 9f5c8c69 / 8ee2d86e. Viewable PNGs
alongside the PPMs (screens look like the real 800x600 game UI: orb
endcaps, middle strip, world through the gaps).

## Verification (2026-10-08, gcc + clang, aarch64)

Authored: PASS (10,474 checks) identical both compilers. REAL:
run-002 gcc / run-003 clang / rerun gcc / run-san ASan+UBSan+leaks —
PASS (107,463 checks) each; all four PPMs byte-identical across
compilers, runs, and sanitizers (cmp = 0). Gates at close: `make poc
test runtime` exit 0; `python3 tools/repo_guard.py tree` -> clean
(0 violations).

## Status

done — both parts landed: crop equality proven per-pixel for two
pinned 800x600 windows over every pipeline stage, and the bottom-bar
layout RE covered with a confident constant table (no negative needed);
all owned files delivered; no production file touched.
