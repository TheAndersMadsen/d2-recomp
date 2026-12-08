# UI_PANEL_COMPOSE — real DC6 UI panel over the real town render (wave 44)
Owner: glm2-ui-panel-compose. First UI-composition tier: REAL panel DC6s
composited onto the REAL composed townE1 render, per-pixel verified from
the final PPM. Production sources READ-ONLY (map_compose, ds1, dt1,
tile_blit, raster, palette, d2pal, dc6).

## Pipeline (sequential painter order: map, then panels)

    townE1.ds1 + 4 TOWN DT1s --d2r_map_compose_multi--> indexed surface
        (1616x968 at view (-672,-64); index 0 never written)
    menupanel.DC6 f0 120x96 + ctrlpnl7.DC6 f0 117x104
        --d2r_dc6_decode_frame--> indexed canvases (0 = transparent)
        --d2r_raster_blit transparent_index=0--> over the map
    ONE ACT1 palette --d2r_palette_apply--> RGB32 -> PPM + FNV pins

## Palette honesty (which palette, and why)

ONE palette — the ACT1 in-game palette (data/global/palette/ACT1/
pal.dat, cross-checked entry-for-entry against the Pal.PL2 base) — is
applied to BOTH the town surface AND the panel pixels. That is the
game's display model: Diablo II renders through a single 8-bit hardware
palette; a DC6 carries indices only (no embedded palette), and UI art
is authored to display under the active act palette in-game. The
consequence is pinned instead of assumed: with one LUT, indexed-blit-
then-apply (path A) and per-asset-apply-then-RGB-compose (path B) are
algebraically identical — asserted whole-buffer on real bytes.

## Contracts (asserted in tests/glm_wave2/ui_panel_compose_test.c)

- Sequential compose == painter order: a panel pixel is written iff its
  decoded index is nonzero; transparent pixels leave the map pixel.
  Authored suite: hand-derived full-surface bytes incl. conflicts
  (panel 1 over wall 0x51 / floor 0x11 / roof 0x90), survivors (0x21,
  0x70 under the transparent window), right-edge clipping, off-surface
  no-ops, opaque-option contrast, idempotent overlap, path A == path B.
- PPM disk truth: the final P6 file is written, closed, re-opened and
  parsed back; >= 64 classified probe pixels match the sequential
  reference (mission bar), plus the whole-file FNV roundtrip.
- Real exhaustive tier: the whole opaque menupanel rect (11,520 px)
  checked pixel-for-pixel == pal.c[panel index] at index level.

## Pin table (FNV-1a 32-bit; gcc == clang, x2 runs byte-identical)

| artifact                                 | FNV      | where |
|------------------------------------------|----------|-------|
| authored town index (sibling)            | a7cf1189 | test pin |
| authored seq index (town+2 panel sites)  | 4b582beb | test pin |
| authored seq RGB                         | 46da42e3 | test pin |
| menupanel.DC6 f0 decode (120x96 opaque)  | 82c5ff85 | test pin |
| ctrlpnl7.DC6 f0 decode (117x104 5031 tr) | b369fdbc | test pin |
| townE1 index only (sibling)              | a700482d | test pin |
| townE1 + both panels, combined index     | fdef2ecd | test pin |
| combined RGB (ACT1 pal.dat == PL2 base)  | d983d735 | test pin |
| final PPM file bytes                     | 90085daa | test pin |

## Real smoke (build/glm2-ui-panel-compose/run-001 gcc, run-002 clang)

Staging sandbox extracted from priv/game/1.14d d2data.mpq (READ-ONLY
inputs; hashes in the test header). menupanel (in-game ESC menu panel)
centered at (748,436), ctrlpnl7 f0 (an 800x600 bottom-bar piece)
lower-left at (40,824) — placement is LANE POLICY (the game centers its
ESC menu on the 800x600 screen; our surface is the full-preset window).
104/104 PPM probes match (56 opaque / 24 panelB-transparent-over-town /
24 town-only); menupanel rect exhaustive 11,520/11,520; determinism x2
in-process and across runs (PPMs byte-identical across compilers).
Viewable PNG alongside the PPM. Done; NEXT: full 800x600 bottom-bar
assembly needs the game's UI layout constants (ui-environment lane);
screen-frame crop tier; hlthmana orbs behind the bar's orb sockets.
