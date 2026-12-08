# glm2-user32-text-adapter — outbox (wave 44)

## FILES

- `runtime/src/user32_text_adapters.c` — new; guest-shaped text adapters
  over the landed stack (tbl -> font_raster -> raster): native core
  (`d2r_user32_text_out/extent`, `_out_key/_extent_key`) + Win32 bodies
  (TextOutA, ExtTextOutA w/ ETO_CLIPPED, GetTextExtentPoint32A, DrawTextA)
  under user32shim guest-memory conventions; per-HDC context attach table;
  clipped sub-surface views for rect clip boxes; opt-in registrar with 4
  stdcall rows; no allocation, deterministic, mutex only around the 8-slot
  table (contexts copied out; renders lock-free).
- `runtime/include/d2r/user32_text_adapters.h` — new; API + honesty
  contract (census scoping, documented deviations, registration story).
- `tests/glm_wave2/user32_text_adapters_test.c` — new; 1956 checks with
  in-test bit-exact font .tbl / DC6 / string .tbl fixture writers, hand-
  derived pixel matrices, and a real d2r arena for the guest-shaped paths.
- `docs/fleet/USER32_TEXT.md` — new (80 lines): census scoping/acceptance,
  composition, test matrix, PROPOSALS with exact diffs.
- `docs/fleet/status/glm2-user32-text-adapter.md` — new; lane status.
- `docs/fleet/outbox/glm2-user32-text-adapter.md` — this file.

Read-only inputs, unchanged: tbl.c/.h, font_tbl.c/.h, font_raster.c/.h,
dc6.c/.h, raster.c/.h, palette.c, user32shim.c/.h, misc_adapters.c,
winshim.c, user32_adapters.c, game_runtime.c/.h, Makefile.

## VERIFY

Direct builds (link set: test + user32_text_adapters.c + font_raster.c +
font_tbl.c + dc6.c + tbl.c + raster.c + palette.c + user32shim.c +
winshim.c + dispatch.c + cpu.c + pe_image.c + address_space.c,
`-std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -pthread -lm`):

```text
gcc   build exit 0 -> user32_text_adapters: PASS (1956 checks)
clang build exit 0 -> user32_text_adapters: PASS (1956 checks)
ASan/UBSan (gcc):   user32_text_adapters: PASS (1956 checks)
ASan/UBSan (clang): user32_text_adapters: PASS (1956 checks)
```

Aggregates at close (build/glm2-user32-text/runtime_full.log kept):

- `make runtime` -> exit 0; 29 `PASS runtime/` rows (mpq, palette,
  pe_image, raster, seh, tbl 612 checks, tile_blit, touch_cursor,
  unitcomp, user32shim, wavfile, winshim, ...), 94 PASS lines total,
  zero FAIL rows.
- `make poc` -> exit 0. `make test` -> exit 0 (24 tests OK).
- `python3 tools/repo_guard.py tree` -> `repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)`.
- Census acceptance: `python3 tools/import_census.py` ->
  `300/371 imports bound (80.9%) | stub-known 46 | missing 25`
  (unchanged by this lane: its rows bind names the guests never import).
- Import-table evidence (read-only, tools/recomp/pe.py): 1.14b
  `PC/Game.exe` USER32 62 / GDI32 23 and 1.14d `Game.exe` USER32 61 /
  GDI32 23 — neither imports TextOutA/ExtTextOutA/GetTextExtentPoint32A;
  DrawTextA is the only imported text-output function. This is why the
  lane's registrar is opt-in and its DrawTextA keeps byte-exact stub
  fallback without an attached context.

Sanitizer commands (exact):

```sh
<cc> -std=c11 -O1 -g -Wall -Wextra -Werror -fno-omit-frame-pointer \
  -fsanitize=address,undefined -fno-sanitize-recover=all -Iruntime/include \
  -o build/glm2-user32-text/ua_test_<cc>_san tests/glm_wave2/... \
  <link set> -pthread -lm
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  build/glm2-user32-text/ua_test_<cc>_san
```

## STATUS

done — honest, tested USER32-shaped text capability over the landed text
stack; all owned files delivered; zero production edits; census-neutral.

## PROPOSALS

1. platform/host/game_runtime.h: add `D2R_GAME_LANE_USER32_TEXT,` after
   `D2R_GAME_LANE_USER32` in the `d2r_game_runtime_lane` enum.
2. platform/host/game_runtime.c: `#include "d2r/user32_text_adapters.h"`
   and add `{"user32_text", d2r_register_user32_text},` immediately after
   the `{"user32", d2r_register_user32},` lane row (array order = run
   order; d2r_register_shim is last-wins, so the real DrawTextA body must
   register after the stub; without an attached text context it IS the
   stub, so the wiring is boot-safe).
3. Host build: compile runtime/src/user32_text_adapters.c into binaries
   linking game_runtime.c.
4. Successors: DT_WORDBREAK wrap; >0xFF code units; ETO_OPAQUE via GDI
   BkColor; real-asset goldens from d2data.mpq font latin pairs.

## NEXT

If the boot lane accepts the game_runtime wiring, re-run the census and
add a DrawTextA rendering probe to the boot evidence; otherwise the
real-asset goldens (font .tbl + DC6 pairs from d2data.mpq, read-only
extraction) are the highest-value pixel-tier follow-up.
