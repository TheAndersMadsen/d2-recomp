# glm2-screen-frame — outbox (wave 44)

## FILES

- `tests/glm_wave2/screen_frame_test.c` — new; authored suite (10,474
  checks: crop helper vs hand bytes, shifted production blit ==
  full-then-crop over 5 clip cases, RE rect table + tiling + orb
  containment, synthetic RE-bar draw == hand loops with clean gaps,
  PPM round-trip + probe read-back) + opt-in REAL smoke (107,463
  checks): the LANDED postcard pipeline rebuilt with sibling pin
  interlocks, TWO pinned 800x600 window variants proven
  crop(full_stage) == windowed_compose per stage (memcmp), and the
  RE-derived bottom bar (800CtrlPnl7 pieces + hlthmana orb fills +
  overlap glass at Game.exe coordinates) verified per-pixel on both
  screens. Unique build dir build/glm2-screen-frame/.
- `docs/fleet/SCREEN_FRAME.md` — new (70 lines); crop convention +
  variants, RE table (function addr / constant / confidence), ESI
  honesty, pin table, evidence, honesty labels.
- `docs/fleet/status/glm2-screen-frame.md` — new; lane status.
- `docs/fleet/outbox/glm2-screen-frame.md` — this file.

Read-only inputs, unchanged: map_compose.c, ds1.c, dt1.c, tile_blit.c,
raster.c, palette.c, d2pal.c, tbl.c, font_tbl.c, dc6.c, font_raster.c
(+ headers), tools/mpq.py, the postcard/ui/sprite/text/pl2 lanes'
staging trees. Real bytes only under build/glm2-screen-frame/
(reflink clones + 3 DC6s extracted from priv/game/1.14d
d2exp/d2data.mpq; run-002, run-003, rerun, run-san, logs, PNGs;
gitignored).

## VERIFY

Build (lane convention; NOT under the `make runtime` wildcard), gcc +
clang `-std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include`, link
= test + map_compose.c + ds1.c + dt1.c + tile_blit.c + raster.c +
palette.c + d2pal.c + tbl.c + font_tbl.c + dc6.c + font_raster.c.
Both compile exit 0, zero warnings.

Authored suite (both compilers):

```text
  authored: shifted-blit == full-then-crop over 5 clip cases OK
  authored: RE rect table + tiling + orb containment OK
  authored: synthetic RE-bar draw == hand recomposition, gaps clean OK
  authored: PPM round-trip + probes OK
screen_frame authored tier: 10474 checks OK      [identical compilers]
```

REAL smoke (staging under build/glm2-screen-frame/sandbox/; run-002
gcc pinned / run-003 clang / rerun gcc / run-san — all PASS, logs):

```text
smoke ds1 .../townE1.ds1: 57691 B, v18 57x41 walls=2 floors=1
  dt1 floor/fence/objects/trees: 144+31+91+117 tiles
smoke sprite decodes: LA 620c57d4 RA 751e805d TR e5d297ff (pins OK)
smoke unit canvas: 151x227, 4672 opaque px, fnv1a=0ffbc399 (pin OK)
real sel L=1..4 record=3404/3345/777/713 (pins OK); font16 pin OK
  pin-discovery (run-001) -> enforced: 800CtrlPnl7 pieces bda72686,
  hlthmana fills 9f5c8c69, overlap glass 8ee2d86e
  window centered (408,184): crop == windowed compose over all 6 stages OK
  window bottom-band (0,368): crop == windowed compose over all 6 stages OK
  crop A cefac3e9 / rgb 16d446fd / ppm 895bb0b1 (pins OK)
  screen A f40a6226 / rgb 3d808049 / ppm 79ed744d (pins OK)
  crop B 16bc098a / rgb 59ae5c91 / ppm f445624d (pins OK)
  screen B 03b6dae7 / rgb 147cfba1 / ppm 39bdd9d5 (pins OK)
  window centered: RE bar covers 42910 px (48510 opaque art px writes
    == hand recomposition), diffs contained in bar/orb rects, gaps OK
  window bottom-band: RE bar covers 43570 px (48510 ...), gaps OK
  bar layer on 0x2A 32b96ea4 (pin OK)
  PPM disk truth: 4 files, probes read back OK (>=16 per file)
rerun: full frame, both windowed pipelines and both screens
  byte-identical in-process OK
screen_frame REAL smoke: 107463 checks OK
```

Cross-run: all four PPMs byte-identical gcc vs clang vs rerun vs
sanitizer (cmp = 0); PNG previews in run-002/. ASan/UBSan
(`-fsanitize=address,undefined`, `detect_leaks=1`): zero reports.

Gates at close: `make poc test runtime` exit 0 (runtime rows PASS,
0 FAIL — the "UnhandledExceptionFilter" line is winshim's expected
test output); `python3 tools/repo_guard.py tree` ->
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

## STATUS

done — both mission parts landed. (1) VIEW CROP: the 800x600 game
viewport taken at two pinned windows; crop == windowed recompose
proven per-pixel for every pipeline stage on the sibling-pinned
postcard frame; crop/screen FNVs + PPMs pinned and rerun-stable.
(2) UI LAYOUT RE: NOT a negative — the constants were recovered with
HIGH confidence (mode-2 800x600 setter, 6-piece bottom-bar placement
table, orb fill/glass anchors, popbelt + menubutton sites, game draw
order; cited by function address in SCREEN_FRAME.md), cross-checked
against the real 800CtrlPnl7/hlthmana/overlap art geometry, and
proven per-pixel on both screens. Honest residuals, documented: the
window placement is LANE POLICY (camera not in preset bytes);
FUN_004983d0's ESI endcap shift is an untraced caller register, ESI=0
reasoned default (required for bottom-flush endcaps, confirmed by
tiling); popbelt row semantics MEDIUM. No boot, no original-renderer
parity claim.

## PROPOSALS

1. ui-panel-compose owner (succession): the postcard's in-plane
   ctrlpnl7 f0 at (40,824) is the d2data 640-era file; the game's
   800x600 bar is 800CtrlPnl7 (d2exp) at the SCREEN_FRAME.md
   coordinates — future panel composition should stage d2exp UI art
   for 800-wide layouts.
2. postcard-present / video lane: the RE screen composite (crop + bar
   at game coordinates) is the natural "presented frame" for an
   800x600 Mode B path (SCREEN_A/B index pins are the expected
   upload source).
3. Makefile (root-owned): none needed — lane-test convention applied.

## NEXT

1. hlthmana fill dynamics: the orb fills are pinned at full level;
   driving the fill height (hp*0x50/max clip rows via FUN_004f64e0)
   over real HP states would animate the globes — needs the level
   struct's hp fields (gameplay lane).
2. 800BorderFrame: d2exp's 800BorderFrame.dc6 (174,669 B) is the
   800x600 screen border — a screen-frame follow-up could pin it via
   the same RE pattern (its draw site is untraced).
3. Popbelt row semantics: confirm the 3-flag/4-row belt grid against
   a belt-open capture (FUN_00499040 constants are pinned; row
   selection logic is the MEDIUM-confidence residual).
