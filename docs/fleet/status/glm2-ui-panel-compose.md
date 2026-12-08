# glm2-ui-panel-compose — lane status (wave 44)

Owner: glm2-ui-panel-compose (flash). UI-composition lane: REAL DC6 UI
panels over the REAL composed town render; map_compose/ds1/dt1/
tile_blit/raster/palette/d2pal/dc6 all READ-ONLY; no git writes, no
boot, no Blizzard bytes in tracked files (authored fixtures in the
test; real bytes only under build/glm2-ui-panel-compose/, gitignored).

## Delivered

`tests/glm_wave2/ui_panel_compose_test.c` — authored suite (461 checks,
byte-exact DT1/DS1/DC6 fixture encoders, hand-derived expectations) +
opt-in real smoke over the lane's sandbox staging:

- Authored: DC6 panel decode == hand table; sequential compose
  (town, then panels) hand-exact including conflict pixels (panel over
  wall 0x51 / floor 0x11 / roof 0x90; transparent-window survivors
  0x21 / 0x70), right-edge clipping, off-surface no-ops, opaque-option
  contrast, idempotent overlap, empty rect, pitch errors, determinism.
- Path theorem: indexed-blit-then-ONE-apply (path A) == per-asset-apply-
  then-RGB-compose (path B), whole-buffer, authored AND real.
- PPM disk truth: final P6 written, closed, re-opened, parsed back;
  authored 85 probes / real 104 probes (mission bar >= 64) all match
  the sequential reference; whole-file FNV roundtrip.
- Real exhaustive tier: opaque menupanel rect 11,520/11,520 px ==
  pal.c[panel index].

`docs/fleet/UI_PANEL_COMPOSE.md` — pipeline, palette honesty, contracts,
pin table, real-smoke facts, NEXT (68 lines).

## Palette honesty

ONE palette for map AND panels: the ACT1 in-game pal.dat (== Pal.PL2
base, entry-for-entry). This is the game's display model (single 8-bit
hardware palette; DC6 carries indices only, no embedded palette). The
path A == path B theorem is the pinned consequence of that choice.

## Real composition (build/glm2-ui-panel-compose/)

Sandbox extracted from priv/game/1.14d d2data.mpq: townE1.ds1 (57,691 B
v18 57x41), TOWN/{floor,fence,objects,trees}.dt1 (383 tiles), ACT1
pal.dat + Pal.PL2, ui/PANEL/{menupanel,ctrlpnl7}.DC6. Real smoke:
1616x968 town (sibling pins: 1,342,110 px, drawn=132 miss=9187
hidden=29, index fnv a700482d) + menupanel f0 (120x96, FULLY OPAQUE,
87 indices, decode fnv 82c5ff85) centered at (748,436) + ctrlpnl7 f0
(117x104, 5,031/12,168 transparent, decode fnv b369fdbc) at (40,824).
Placement is documented LANE POLICY (not game byte-truth). Combined
index fnv fdef2ecd, RGB fnv d983d735 (pal.dat == PL2 base), PPM file
fnv 90085daa. Viewable PNG next to the PPM in run-001/.

## Verification (2026-10-08, gcc + clang, aarch64)

Authored: PASS (461 checks), identical both compilers. Real smoke run-001
(gcc) / run-002 (clang): OK; PPMs BYTE-IDENTICAL across compilers and
runs (x2 stability). ASan/UBSan (-O1 -fsanitize=address,undefined,
detect_leaks=1): clean, authored + real. Gates at close: `make poc test
runtime` exit 0 (32 PASS runtime rows, 0 FAIL); `python3
tools/repo_guard.py tree` → clean (0 violations).

## Status

done — real-panel-over-real-town composition proven per-pixel from the
PPM on disk; all owned files delivered; no production file touched.
