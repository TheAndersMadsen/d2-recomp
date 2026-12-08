# status — glm2-user32-text-adapter (wave 44)

Owner: glm2-user32-text-adapter (flash). USER32 text adapter lane over the
landed text stack (tbl.c, font_tbl.c, font_raster.c, raster.c, palette.c);
user32shim.c, misc_adapters.c, winshim.c and all other production files
read-only; no git writes, no boot, no Blizzard bytes in tracked files.

## Delivered (all NEW files)

`runtime/src/user32_text_adapters.c` + `runtime/include/d2r/
user32_text_adapters.h` — guest-shaped text adapters composing the landed
stack: native core (TextOutA-class `d2r_user32_text_out`, GetTextExtent
Point32-class `d2r_user32_text_extent`, TBL-key `d2r_user32_text_out_key`
/`extent_key` over d2r_font_raster) + guest-shaped Win32 bodies
(TextOutA, ExtTextOutA w/ ETO_CLIPPED, GetTextExtentPoint32A, DrawTextA)
reading strings through d2r_load8 under user32shim conventions; per-HDC
context attach table (8 slots, mutex-guarded, borrowed buffers,
lock-free renders); DrawTextA rect clip boxes + ETO_CLIPPED via clipped
sub-surface views (all pixel writes inside raster.c's contract); opt-in
`d2r_register_user32_text()` registrar (4 stdcall rows: TextOutA=5,
ExtTextOutA=8, GetTextExtentPoint32A=4, DrawTextA=5). No allocation,
deterministic, house error enums + errstr.

`tests/glm_wave2/user32_text_adapters_test.c` — 1956 authored-fixture
checks (in-test bit-exact font .tbl / DC6 / string .tbl writers, hand-
derived pixel matrices, real d2r arena for the guest-shaped paths).

Key scoping finding (honesty): the 1.14b AND 1.14d Game.exe import tables
contain NO TextOutA/GetTextExtentPoint32 — the only imported text function
with a no-render body is DrawTextA. My module gives it a real body behind
an opt-in registrar whose no-context path delegates to d2r_DrawTextA
(byte-exact stub behavior), so wiring can never regress a text-less boot.

## Verified

gcc 16.1.1 + clang 22.1.8 (aarch64 Linux), `-std=c11 -O0 -g -Wall -Wextra
-Werror`: both compile clean and `PASS (1956 checks)`; ASan/UBSan
(-O1 -fsanitize=address,undefined -fno-sanitize-recover=all,
detect_leaks=1): PASS both. `make runtime` exit 0 (29 module PASS rows,
0 FAIL); `make poc` exit 0; `make test` exit 0 (24 tests OK);
`python3 tools/repo_guard.py tree` -> clean (0 violations);
`python3 tools/import_census.py` -> `300/371 imports bound (80.9%)`
unchanged (census-neutral rows). Full evidence in the outbox file.

## Status

done — no production file touched; census acceptance met; wiring is a
PROPOSAL (game_runtime.h/.c diffs in docs/fleet/USER32_TEXT.md).
