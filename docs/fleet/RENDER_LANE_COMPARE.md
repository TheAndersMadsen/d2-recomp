# RENDER_LANE_COMPARE — original-renderer ground truth for text (wave 44)

Lane `glm2-render-lane-compare` (REQUEUE, scout-first contract). VERDICT:
original-renderer ground truth IS reachable — at the leaf, today, with the
landed difftest machinery. The REAL 1.14d Game.exe cel-blit runs in the
Unicorn oracle on REAL font frame bytes and writes EXACTLY the pixels the
tracked mini-decoder predicts: **12/12 glyph probes EXACT x 2 seeds**. The
full string path is named and byte-pinned but NOT driven end to end — the
residual (un-RE'd font-object/D2CMP layouts) is the successor lane, with
the oracle design below.

## The chain (named; byte-pinned in the sandbox by the tracked test)

| stage | 1.14d VA | role |
|---|---|---|
| DrawUnicodeText | 0x502320 | wrapper (Mir/D2GL community name) |
| text worker | 0x501a80 | per-char walk, global surface at [0x841d88] |
| D2Gfx slot-34 wrapper | 0x4f64b0 | reads driver-table ptr [0x7c8cc0], calls [tbl+0x88] |
| GDI slot-34 impl | 0x6c85a0 | clip + palette-table globals; table 0x74c4a8 |
| D2CMP dispatcher | 0x6014c0 | cel ctx [+0x34]/[+0x3c]; dispatch [0x6e3688] |
| cel blit (leaf) | 0x608540 | DC6-RLE pixel loop, `ret 0x24` (9 stack args) |

## Probe method (all game-derived bytes under build/, none tracked)

SeedState page-OVERRIDES place a crafted frame struct (DC6 header + real
RLE) at 0x2A000000 and a 0xAA sentinel surface at 0x2B000000;
`Oracle(..., own_pcs=blit pcs)` runs blit + row-locator natively; `img.
write(0x8F03C8, 1)` selects the clipped path; args `(x=0, col=0, clipW=w,
pitch=64, rowDelta=0, rows=h, tables=NULL)` — NULL tables take the
plain-copy arm (menu text draws gamma=0xFF/palShift=0 upstream: no
tables). `res.dirty` returns every written byte: rows run bottom-up
(non-flipped DC6), dst anchored at `DST_VA + pitch*(h-1)`.

## Comparison table (probe_results.json; sandbox sha256 631066c1649c…)

| font | codes | FNV-1a-64 of the original-drawn surface (pitch x h, 0xAA bg) |
|---|---|---|
| font16 | 41/67/38/57/21/2f | bd1a108963275731 f9b7cc588e566f32 5a5a7bfa73c2849e f54d1b5acafcd182 23072052182b16c4 dc6121639543e035 |
| font24 | 41/67 | b2d98252453a2efe 5966d1c257926f34 |
| font30 | 38/41 | a41fd0045c871d2c 8c211745241aa2e9 |
| font42 | 41/67 | 390fcab20ac023cc 99229f87dd4245e9 |

EXACT = status ok, zero stub calls, every ink pixel == decode, touched set
== ink set (no spurious writes), identical across seeds 0/1 (ink counts
62..386 px). These are the same real frames our pinned renders
(FONT_REAL_RENDER/FONTS_LATIN_WIDEN) compose: original blit == Python
decode == our font_raster glyph pixels.

## Negative (honest scope)

The ≥8 full-STRING renders were NOT driven: 0x501a80 reads the loaded-font
global (0x501840/0x502ef0) and loader-built glyph entries; 0x6014c0 walks
D2CMP cel-ctx fields [+0x34]/[+0x3c] — both RE'd only partially; crafting
them is hours of focused RE, not a machinery gap.

## Successor oracle design (concrete)

1. RE font object: SetUnicodeTextFont 0x502ef0 + 0x501840 — glyph-entry
   layout, per-glyph cel ctx; overrides can then stage a full font.
2. RE D2CMP cel ctx: accessors 0x6018c0/.../0x601950 read [+0x3c]; ctx
   [+0x34] data struct {type=6, flags bit2, subtype idx}.
3. Chain-run 0x502320+0x501a80+0x4f64b0+0x6c85a0+0x6014c0 native
   (own_pcs = union), overrides for [0x841d88], [0x7c8cc0]=0x74c4a8,
   [0x7c9138/c/50/54], [0x98a168/c]; compare vs the 264 pinned renders.

## Reuse + reproduce

Everything exists (sandbox+meta+pcode export, oracle venv, fonts): run
`python3 tests/glm_wave2/render_lane_compare_test.py` (5 tests; SKIP
degrades without staging); untracked scouts under build/.
