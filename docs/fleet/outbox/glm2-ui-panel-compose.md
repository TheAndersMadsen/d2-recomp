# glm2-ui-panel-compose — outbox (wave 44)

## FILES

- `tests/glm_wave2/ui_panel_compose_test.c` — new; authored suite
  (461 checks: DC6 panel fixture decode == hand table, sequential
  compose hand-exact with conflict/clip/outside pixels, path A ==
  path B, PPM roundtrip with 85 probes, blit semantics, determinism)
  + opt-in REAL smoke: real townE1 compose (sibling pins) + TWO real
  UI panels (menupanel f0, ctrlpnl7 f0) blitted over it, ONE ACT1
  palette for both assets, final PPM re-opened from disk with 104/104
  classified probes (>= 64 mission bar) + 11,520-px exhaustive panel
  rect + whole-file FNV. Unique build dir build/glm2-ui-panel-compose/.
- `docs/fleet/UI_PANEL_COMPOSE.md` — new; pipeline, palette honesty,
  contracts, FNV pin table, real-smoke facts, NEXT (68 lines).
- `docs/fleet/status/glm2-ui-panel-compose.md` — new; lane status.
- `docs/fleet/outbox/glm2-ui-panel-compose.md` — this file.

Read-only inputs, unchanged: map_compose.c/.h, ds1.c, dt1.c,
tile_blit.c, raster.c/.h, palette.c, d2pal.c/.h, dc6.c/.h, Makefile,
tools/mpq.py. Real bytes only under build/glm2-ui-panel-compose/
(sandbox extracted from priv/game/1.14d d2data.mpq; run-001, run-002,
run-san, logs; gitignored).

## VERIFY

Build (lane convention; NOT under the `make runtime` wildcard), gcc +
clang `-std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include`, link =
test + map_compose.c + ds1.c + dt1.c + tile_blit.c + raster.c +
palette.c + d2pal.c + dc6.c. Both compile exit 0, zero warnings.

Authored suite (build/glm2-ui-panel-compose/, both compilers):

```text
ui_panel: authored DC6 panel decode == hand table (12x10)
ui_panel: seq index fnv1a=4b582beb
ui_panel: seq rgb fnv1a=46da42e3
ui_panel: sequential compose hand-exact (conflicts+clip+outside),
          path A == path B
ui_panel: authored PPM roundtrip 85 probes (op=56 tr=13 town=16),
          file FNV roundtrip OK
ui_panel: blit semantics (opaque option, idempotent overlap, empty
          rect, pitch errors)
ui_panel: full pipeline deterministic (double run)
ui_panel_compose: PASS (461 checks)          [identical both compilers]
```

Real smoke (staging under build/glm2-ui-panel-compose/sandbox/;
READ-ONLY; run-001 gcc / run-002 clang — logs identical except paths,
PPMs byte-identical):

```text
smoke ds1 .../townE1.ds1: 57691 B, v18 57x41 walls=2 floors=1
  dt1 floor.dt1: 1008003 B, 144 tiles | fence.dt1: 423367 B, 31 tiles
  dt1 objects.dt1: 661515 B, 91 tiles | trees.dt1: 511673 B, 117 tiles
smoke panel menupanel.DC6 frame0: 120x96 opaque=11520/11520
  distinct=87 decode fnv1a=82c5ff85
smoke panel ctrlpnl7.DC6 frame0: 117x104 transparent=5031/12168
  decode fnv1a=b369fdbc
smoke sequential compose: menupanel@(748,436) ctrlpnl7@(40,824) over
  1616x968 town (town-only index fnv1a=a700482d, sibling pin);
  combined index fnv1a=fdef2ecd
smoke path A == path B: indexed-blit-then-apply == per-asset RGB
  sequential compose (whole 1616x968 buffer)
smoke palette honesty: ONE ACT1 palette (pal.dat; PL2 base identical)
  applied to map AND panels; rgb fnv1a=d983d735
smoke ppm .../townE1_menupanel_ctrlpnl7.ppm: file fnv1a=90085daa
  (read-back matches)
smoke menupanel rect exhaustive: 11520/11520 pixels == pal.c[panel
  index]
smoke ppm probes: 104/104 match (op=56 panelB-transparent=24
  town-only=24)
ui_panel_compose smoke: OK
```

ASan/UBSan (run-san, `-O1 -fsanitize=address,undefined
-fno-sanitize-recover=all`, `ASAN_OPTIONS=detect_leaks=1`): authored
PASS (461 checks) + real smoke OK, zero reports.

Gates at close: `make poc test runtime` exit 0 (32 `PASS runtime/`
rows, 0 FAIL); `python3 tools/repo_guard.py tree` →
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

## STATUS

done — REAL DC6 UI panels (menupanel f0 fully opaque; ctrlpnl7 f0 with
5,031 transparent px) composited onto the REAL composed townE1 render
in sequential painter order, verified per-pixel: 104/104 probe pixels
read back from the final PPM match the sequential compose (map, then
panels), plus the exhaustive opaque-panel rect and byte-identical x2
runs across compilers. Honesty labels: index/RGB/PPM FNVs are
byte-truth of the decode+compose path; panel placement is LANE POLICY
(documented); "looks like the game" pixel-truth is corroborated by the
viewable PNG, not claimed as game-output parity (no boot).

## PROPOSALS

None — no shared file needed changes. (The lane consumed map_compose,
raster_blit, palette and dc6 exactly per their documented contracts;
the wave-44 lane-test convention — tests/glm_wave2/ outside the `make
runtime` wildcard — was applied as in map-compose/town-palette.)

## NEXT

1. Bottom-bar assembly: ctrlpnl7's 6 frames are the 800x600 bar's
   pieces; assembling needs the game's UI layout constants — a
   ui-environment lane (RE: the panel-draw call sites in Game.exe).
2. Screen-frame tier: real 800x600 view crop (map_compose view window)
   + panels at game screen coordinates; hlthmana orbs behind the bar's
   orb sockets as the depth-order extension.
