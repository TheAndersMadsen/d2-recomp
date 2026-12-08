# FONT_RASTER_MISS_FALLBACK — the game's miss semantics in font_raster

Lane `glm2-font-raster-miss-fallback` (wave 44 bench #52; ROOT-ROUTED
owner fix — font_raster's owner lane is terminal). Oracle:
RENDER_SWEEP_264 proved the game's miss semantics at instruction level:
NO skip/stop policy — getter 0x501690 adds 0x1B2 (= 31*14) to the
record base and the worker draws **fallback record 31 (code 0x1F)** with
ITS advance width byte and CONTINUES (dst(skip)==dst(stop) per (font,L)).

## What landed (additive; default policy unchanged)

- `D2R_FONT_RASTER_MISS_FALLBACK` + `D2R_FONT_RASTER_MISS_FALLBACK_RECORD`
  (31u) in runtime/include/d2r/font_raster.h. MISS_SKIP/STOP keep their
  values and byte-identical behavior (landed contracts; the untouched
  1305 original checks still PASS).
- runtime/src/font_raster.c: a miss resolves font record 31 by RECORD
  ORDER (the game's arithmetic — not a code lookup), then draws it
  exactly like a normal glyph (frame = record's frame field, advance =
  record's width byte) and continues. measure() mirrors render(). If
  record 31 is itself unresolvable (absent / present==0 / frame OOR —
  never true of stock Latin data), that miss degrades to MISS_SKIP
  semantics: draw nothing, advance 0, continue. Shared-file rule
  honored: every edit gate-verified before the next.

## Oracle acceptance (tests/glm_wave2/font_raster_miss_fallback_test.py)

The 96 sweep fallback-compose rows (4 fonts x 12 real ENG strings x
skip/stop labels, U+0100 injected mid-string) re-rendered through the C
MISS_FALLBACK path on the oracle surface (640 x cell+2, bg 0xAA, pen
(0,0)); surface FNV-1a-64 must equal the artifact's `fallback_fnv`
(== the game dst FNV). Evidence bar was >=16 rows byte-equal; result:
**96/96 byte-equal, x2 compilers** (gcc + clang harnesses), 48 distinct
composes, and the dst(skip)==dst(stop) invariant re-asserted 48/48 in
the artifact AND in fresh renders. Bonus regression: all 168 miss-free
rows (120 probes + 48 asis) under the DEFAULT policy — **168/168
byte-equal** (x2 compilers): the plain path is byte-identical on real
data. Universe rebuilt from tracked logic (font_real_render_test) and
cross-checked 1:1 vs the sweep artifact. SKIP-not-fail without build/
staging (verified: artifact moved away -> OK skipped=5, restored -> OK).

## Authored-side coverage (tests/glm_wave2/font_raster_test.c §10)

Self-contained 32-record fixture (record 31 = code 0x1F, adv 2,
frame 0): per-glyph fallback + continue (hand-derived bytes), fallback
draw == drawing 0x1F directly (memcmp), advance = record 31's width
byte, measure/render agreement, clipped fallback frame, ascii wrapper,
policy distinctness, degrade paths (== MISS_SKIP dst) — 1305 -> 1629
checks, gcc == clang, ASan/UBSan clean.

## Verify

    gcc|clang -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
      -o out tests/glm_wave2/font_raster_test.c runtime/src/font_raster.c \
      runtime/src/font_tbl.c runtime/src/dc6.c runtime/src/raster.c
    ./out                                    # PASS (1629 checks), both
    python3 tests/glm_wave2/font_raster_miss_fallback_test.py -v  # OK (5)
    make poc test   # exit 0 (24 tests OK)  |  make runtime  # exit 0
    python3 tools/repo_guard.py tree           # clean

Rerun stable x2 (C + oracle). Shared-file regression, landed lanes
linking font_raster.c (gcc direct builds, all PASS unchanged):
user32_text_adapters 1956 / multiline_drawtext 207 / text_over_map 38 /
screen_frame 10474 / town_postcard 369+REAL 1158 / postcard_present REAL 16,940,895.

## Honesty

The fallback is record-order (31), not code-lookup: on non-stock tables
whose record 31 is not 0x1F we still draw record 31 (the game's
arithmetic); "code 0x1F" is the stock-table identity, not an enforced
invariant. Byte-equality was verified on the four stock pin-set fonts.
