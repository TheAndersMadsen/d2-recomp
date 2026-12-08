# glm2-multiline-drawtext — outbox (wave 44)

## FILES

- `tests/glm_wave2/multiline_drawtext_test.c` — new; DT_WORDBREAK-style
  word-wrap rectangle layout over map panels. Authored tier (216
  checks, always runs): 1x1 DS1/DT1 town through real map_compose +
  raster_fill panel stand-in + 5-glyph authored font (blank space,
  hole-y 'A', 9-px too-long 'D'); hand-derived wrap tables and pixels
  for: clean 3-line wrap, separator/trailing-space consumption at
  breaks, interior multi-space advance, empty line/text, overlong word
  (honest `overflow` label, unbroken), production WORDBREAK-absence
  pin (DT_WORDBREAK set == unwrapped render, FNV-identical), CALCRECT
  contrast (unwrapped 13 > rect 6). REAL tier (opt-in, SKIP without
  staging; 6058 checks, ~0.4 s): real town compose (a700482d sibling
  pin) + real menupanel/ctrlpnl7 DC6s (sibling pins fdef2ecd/d983d735
  combined frame); deterministic TBL selection (printable ASCII, wraps
  to 3..8 clean lines at the rect) -> block A record 720 (84 codes,
  rect 756,444 w 104: 8 lines / 15 words / max_w 97) over menupanel,
  block B record 730 (53 codes, rect 48,832 w 100: 6 lines / 9 words /
  max_w 84) over ctrlpnl7; per block: one-pass per-word render ==
  sequential line-by-line compose (whole-surface memcmp), >= 8 probe
  pixels per line in the PPM read-back (232 total, 29 lines), whole-
  surface exhaustive writer-map check (topmost painter-order writer /
  baseline / untouched outside), wrap-break table (word, line, pen)
  written under build/, per-line guest DrawTextA rc == font height
  with rc sum == wrap height and FNV == one-pass, CALCRECT unwrapped
  width vs rc (701 vs 104; 436 vs 100); overflow demonstration (block
  A at rect w 12: 14 of 15 words labeled overflow, verified the same
  way); showcase frame with both blocks palette-applied (pure-LUT
  read-back). Lane pins a7a46664 / dbc77881 / 6eefce43 / 19a16fec /
  96b16cfd / 844ec3fa; font16 space frame asserted fully transparent
  per run. gcc == clang == ASan/UBSan/LSan clean; reruns byte-
  identical.
- `docs/fleet/MULTILINE_DRAWTEXT.md` — new; exactly 70 lines: which
  implementation (harness-side wrap; production body has none), the
  stated wrap contract, verification stack, pins, facts, honesty,
  reproduction.
- `docs/fleet/status/glm2-multiline-drawtext.md` — new; lane status.
- `docs/fleet/outbox/glm2-multiline-drawtext.md` — this file.

Read-only inputs, unchanged: map_compose/ds1/dt1/tile_blit/raster/
palette/d2pal/tbl/font_tbl/dc6/font_raster/address_space/
user32_text_adapters/user32shim/winshim/dispatch/cpu/pe_image, the
Makefile, and every other lane's staging tree (real bytes reflink-
copied into build/glm2-multiline-drawtext/run-001/sandbox/ via
cp --reflink=always from the text-over-map / ui-panel-compose /
font-real-pair / tbl-real-verify staging).

## VERIFY

build/glm2-multiline-drawtext/run-001 (gcc 16.1.1 + clang, aarch64;
`-std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include`, 18-module
link set per the test header):

    cc ... -o out tests/glm_wave2/multiline_drawtext_test.c \
       runtime/src/{map_compose,ds1,dt1,tile_blit,raster,palette,d2pal,
       tbl,font_tbl,dc6,font_raster,address_space,user32_text_adapters,
       user32shim,winshim,dispatch,cpu,pe_image}.c
    ./out <outdir>                              # authored tier
    ./out REAL <outdir> <ds1> <pal.dat> <Pal.PL2> <string.tbl> \
        <fontdir> <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> \
        <menupanel.DC6> <ctrlpnl7.DC6>          # real tier

    multiline_drawtext: PASS (216 checks)          # authored, gcc
    multiline smoke: OK (6058 checks)              # real, gcc+clang
    diff real_gcc.log real_clang.log  -> identical
    diff real_gcc.log run-002.log     -> identical (rerun stable x2)
    cmp all 4 PPMs + 3 wrap tables    -> identical everywhere
    gcc -fsanitize=address,undefined  -> both tiers clean, 0 leaks

Gates: `make poc` rc=0; `make test` rc=0; `make runtime` rc=0 (98
PASS / 0 FAIL); `python3 tools/repo_guard.py tree` -> "clean — no
Blizzard binaries/assets tracked (0 violations)".

## STATUS

done. Mission complete against the evidence bar: >= 2 real multi-line
blocks (A: 8 lines, B: 6 lines, both >= 3); per-line pixel
verification (>= 8 probes/line, 232 total, plus exhaustive surface
checks); wrap-break tables (word, line, pen) for every block
including the overflow run; rerun stable x2; gcc == clang. Edge cases
(overlong word with honest label, trailing spaces, empty line) covered
on authored fixtures AND the overlong case on real bytes. Honest
scope note: pixel truth is intra-pipeline + cross-lane pins, not
original-renderer truth.

## PROPOSALS

1. user32_text_adapters.c (owned by glm2-user32-text, landed): wire
   `md_wrap`'s contract into `d2r_user32_text_draw_text_a` behind
   DT_WORDBREAK — the body currently treats the flag as absent
   (pinned here as a regression row). The harness implementation is
   the tested reference: greedy space-break layout, break spaces
   consumed, advance = line_height (default font->height), overlong
   words placed alone + flagged (honest policy), empty line = one
   advance. Suggested shape: a `d2r_user32_text_wrap_layout()`
   exported from the adapter module + a wrap branch in DrawTextA
   before the '\n'-only path; the lane's probes/sequential-compose
   conventions transfer directly as tests.
2. USER32_TEXT.md (same owner): its "Successor lanes: DT_WORDBREAK
   wrap" NEXT item is now designed + evidenced — this lane's doc is
   the spec to fold in when the body gains the flag.
3. FLEET_WAVE44 bench: bench #2 follow-on "glm2-town-postcard" can
   use this lane's wrapped blocks for its text layer (multi-line
   instead of single-line pens) — its call.

## NEXT

Highest value: adopt PROPOSAL 1 (production DT_WORDBREAK in the
adapter, reusing this harness as the test oracle) — it closes the
last text-vertical gap flagged in USER32_TEXT.md; after that, the
town-postcard composition is the natural consumer.
