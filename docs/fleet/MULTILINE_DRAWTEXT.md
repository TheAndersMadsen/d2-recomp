# MULTILINE_DRAWTEXT — DT_WORDBREAK-style wrap over map panels (w44)
Owner: glm2-multiline-drawtext (bench #11; text-over-map proposal 3;
text stack + DrawTextA body READ-ONLY): word-wrap layout over real UI
panels on the real town render.

## Which implementation

The production `d2r_user32_text_draw_text_a` does NOT wrap — its
header states "Unsupported, treated as absent: WORDBREAK (no wrap)",
the body splits only on '\n'. THIS LANE implements the wrap layout in
the HARNESS (`md_wrap` in tests/glm_wave2/multiline_drawtext_test.c),
pinning the absence as a regression row (DT_WORDBREAK set == unwrapped
render, FNV-identical); wiring it into the adapter = PROPOSAL.

## Harness wrap contract (stated, then asserted)

Words = maximal non-space runs; ' ' separates; '\n' is a hard break.
Greedy fill from rc.x: a word with `s` separators before it stays iff
`pen_rel + s*space_adv + word_w <= rc.w`; widths are font_raster
measure advance sums (one metric for math and pixels). At a break ALL
separator spaces are consumed; the slice runs first-word-start..
last-word-end (interior spaces advance). Lines lay downward with the
KNOWN ADVANCE = the font header height (font16: 10). OVERLONG WORD
(honest label): wider than the whole rc -> placed ALONE unbroken, line
labeled `overflow`; rc width wraps, it does not clip. EMPTY line
renders nothing, consumes one advance; empty text = 0 lines. font16's
space frame is asserted fully transparent per run.

## Verification per real block (A over menupanel, B over ctrlpnl7)

One-pass per-word render memcmp'd WHOLE-surface vs the sequential
line-by-line compose; >= 8 probe pixels per line verified in the PPM
read-back against the topmost-writer map; the whole 1616x968 surface
verified exhaustively (glyph-rect union == topmost painter-order
writer, else baseline; outside == untouched town+panel); per-line
guest DrawTextA (rect = line pen -> corner) returns the font height,
rc sum == wrap height, same whole-surface FNV; DT_CALCRECT reports the
UNWRAPPED width (701 vs 104; 436 vs 100); wrap-break table (word,
line, pen) per block under build/.

## Pins (run-001, gcc == clang)

town a700482d == map-compose; town+panels fdef2ecd / d983d735 ==
ui_panel_compose; font16 frame FNV-1a-64 6bf39c0a0a9010ff ==
FONT_REAL_PAIR; string.tbl count 5391. Lane pins: A = record 720
(84 codes, rect 756,444 w 104) 8 lines / 15 words / max_w 97, FNV
a7a46664; B = record 730 (53 codes, rect 48,832 w 100) 6 lines / 9
words / max_w 84, FNV dbc77881; overflow demo (A at w 12) 15 lines /
14 overflow, FNV 6eefce43; showcase 19a16fec/96b16cfd/844ec3fa.

## Real-run facts (build/glm2-multiline-drawtext/run-001)

Authored tier 216 checks (always runs): every contract edge case
plus the WORDBREAK-absence pin and CALCRECT contrast. REAL tier 6058
checks ~0.4 s: 232 probe pixels (29 lines x 8) + 3 exhaustive surface
checks; logs + 4 PPMs + 3 wrap tables byte-identical across gcc/clang
and reruns; sanitizers clean.

## Honesty + reproduction

Game bytes stay under build/ (reflink sandboxes, never committed); the
RENDERER and wrap layout are ours; pixel truth is intra-pipeline, vs
the ORIGINAL renderer is the render-lane comparison — not claimed. The
overlong-word policy (no character-level hard break) is a stated lane
choice (Win32 behavior there is version-dependent). Build the 18-module
link set in the test header; authored: `./out <outdir>`. REAL:
reflink-copy townE1.ds1, the 4 TOWN DT1s, ACT1 pal.dat + Pal.PL2, ENG
string.tbl, font16.{tbl,DC6}, menupanel.DC6 + ctrlpnl7.DC6 under the
run's sandbox/ and run `./out REAL <outdir> <ds1> <pal.dat|-> <PL2|->
<string.tbl> <fontdir> <DT1 x4> <menupanel.DC6> <ctrlpnl7.DC6>` (SKIPs
without staging; PPMs under build/).