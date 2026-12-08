# USER32_TEXT — guest-shaped text adapters (wave 44, glm2-user32-text-adapter)

Status: LANDED and tested (`runtime/src/user32_text_adapters.c` + header +
`tests/glm_wave2/user32_text_adapters_test.c`, 1956 authored-fixture
checks, gcc 16.1.1 + clang 22.1.8 `-Wall -Wextra -Werror` clean, ASan/UBSan
clean with leak detection). Composition only — tbl.c / font_tbl.c / dc6.c /
font_raster.c / raster.c / user32shim.c are read-only neighbors, unchanged.
## Census facts that scope this module (ACCEPTANCE CHECK)

From `python3 tools/import_census.py` + direct import-table reads (both
1.14b `PC/Game.exe` and 1.14d `Game.exe`, via tools/recomp/pe.py): USER32
61/61 bound (1.14b: 62/62), GDI32 23/23 — but **neither image imports
TextOutA, ExtTextOutA or GetTextExtentPoint32A**. The text-shaped USER32
surface is exactly: `DrawTextA` (catalogue-verified stdcall 20 B),
`wsprintfA`/`wvsprintfA` (real), `CharNextA`/`CharLowerBuffA` (real),
`LoadStringA` (0 = not found); GDI adds `GetCharWidthA` (fixed 8 px stub),
`SetTextColor`/`SetBkColor`/`SetBkMode` (tracked, unused). D2 draws UI
text through D2Win's own fonts (the landed font_tbl + font_raster stack),
not GDI text. So this lane ships the TextOutA-class capability the stack
lacked AND the real body for the one imported text function that had none
(DrawTextA counted `lines*16`, drew nothing). Census acceptance: must stay
`300/371 (80.9%)` — my rows bind names the guests never import, so every
row is census-neutral (verified post-landing).

## Composition

    guest bytes (d2r_load8) or TBL value (d2r_tbl_lookup)
      -> widen unsigned (stock Latin identity; no unicode)
      -> d2r_font_raster_measure        GetTextExtentPoint32-class
      -> d2r_font_raster_text           TextOutA-class blit
           -> d2r_dc6 frames -> d2r_raster (clipped, transparent, remap)
           -> caller's d2r_surface (palette-indexed, guest resolution)

Context = `d2r_user32_text_ctx` (font + sheet + surface + scratch, all
borrowed; optional string TBL + remap + line advance), attached per HDC key
(8 fixed slots, mutex-guarded, copied out for lock-free renders). DrawTextA
rect clips and ETO_CLIPPED draw through a clipped sub-surface VIEW (same
pitch, advanced origin, truthful remaining-byte count) so all pixel writes
stay inside raster.c's tested contract. No allocation; deterministic.

Honest scope: monochrome/8-bit indexed blit at guest resolution; kerning-
free; no unicode, word wrap (DT_WORDBREAK ignored), tab expansion, or `&`
prefix stripping; no ETO_OPAQUE; `lpDx` ignored. Win32-shaped names render
RAW guest bytes; key-addressed drawing (D2Lang shape) is the separate
`_out_key`/`_extent_key` pair and never falls back on a miss. DrawTextA
without a context delegates to `d2r_DrawTextA` (byte-exact stub behavior),
so wiring can never change a text-less boot path; every other function
fails Win32-style (0) without touching guest memory.

## Test matrix (1956 checks; in-test bit-exact font .tbl + DC6 + string
## .tbl writers, hand-derived pixel expectations, no Blizzard bytes)

Exact "AB"/"WA"/"AX" matrices (zero-advance overdraw, unknown-glyph SKIP,
advance-vs-ink); measure/render agreement; empty string (cb==0 parity);
edge clipping + pitch padding untouched; TBL key draw == raw draw, key
miss; shift remap w/ transparency; attach table (replace, slots, reset);
guest TextOutA (count + NUL forms), GetTextExtentPoint32A (guest SIZE),
ExtTextOutA ETO_CLIPPED, DrawTextA (plain/CALCRECT/SINGLELINE x
CENTER/VCENTER/RIGHT, multiline, empty-string stub parity); no-context
fallback == stub (rect untouched); scratch-short ERR (surface untouched);
over-cap; shim-fn rows via the published table with a stack `d2r_cpu`;
registrar shape; determinism.

## PROPOSALS (files this lane does not own) + REMAINS

1. `platform/host/game_runtime.h`: insert `D2R_GAME_LANE_USER32_TEXT,`
   right after `D2R_GAME_LANE_USER32` in the `d2r_game_runtime_lane` enum.
2. `platform/host/game_runtime.c`: include `"d2r/user32_text_adapters.h"`
   beside `"d2r/user32_adapters.h"` and insert the lane row AFTER the
   user32 row (array order = run order; d2r_register_shim is last-wins per
   name, so the real DrawTextA body must register after the stub):
   `{"user32", d2r_register_user32},` -> add
   `{"user32_text", d2r_register_user32_text},` on the next line.
3. Host build files: compile `runtime/src/user32_text_adapters.c` into any
   binary linking game_runtime.c (it pulls user32shim.c, already a dep).
4. Successor lanes: DT_WORDBREAK wrap; >0xFF code units; ETO_OPAQUE via
   resolved GDI BkColor; real-asset goldens (d2data.mpq
   `data\local\font\latin\` pairs) extracted read-only under build/.
5. Wiring acceptance = boot lane re-runs the census + a DrawTextA render
   probe once the game_runtime lane lands; no guest imports the new rows.
