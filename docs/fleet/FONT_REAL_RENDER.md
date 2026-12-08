# FONT_REAL_RENDER — real strings × real fonts → rendered text (wave 44)

Lane `glm2-font-real-render`, LANDED — the text vertical's final
authored→real upgrade: menu-text-e2e's REAL strings + font-real-pair's
REAL fonts through d2r_font_raster_text AND the user32 DrawTextA body.
13 tests (6 truth-model + 7 real; `OK (skipped=7)` without stagings).

## Pipeline (strings, fonts, modules REAL; only the renderer is ours)

    REAL string TBL (build/glm2-tbl-real-verify/.../d2data eng
      string.tbl, READ-ONLY, 5391 records pinned) → d2r_tbl_open →
      d2r_tbl_at ITERATION: first printable record of each len 1..12
    REAL pairs (build/glm2-font-real-pair/.../font{16,24,30,42}.tbl
      + .DC6, READ-ONLY) → d2r_font_tbl_open + d2r_dc6_parse: 256/256
      records resolve; 256/256 frames decoded, running FNV == Python
      mini-decoder == FONT_REAL_PAIR.md pins (cross-lane)
    renders per font: each DISTINCT string code (30) ALONE on a frame-
      sized unclipped surface, plus each string asis | skip (MISS_SKIP;
      0x100 — absent from every 256-glyph font — at vlen/2) | stop
      (MISS_STOP); surface = measure() advance × height
    asis ALSO via d2r_user32_text_draw_text_a (guest body, real d2r
      arena, rect == surface, DT_TOP|DT_LEFT) → FNV-identical; every
      render: FNV-1a-64 (index + RGB) + P6 PPM — 264 PPM-backed + 48
      DrawTextA renders per run × {gcc, gcc-rerun, clang}

## Glyph-level truth

All 120 (font × distinct-code) probes are BYTE-EXACT vs the Python
compose of the real DC6 frame at the pen, and the PPM is read back and
checked PIXEL BY PIXEL (ink → index, transparent → background, outside
→ background): every glyph's rendered pixels ARE the sheet's frame at
the expected position.  Strings equal the sequential compose (advance =
record width byte, top-aligned, index 0 transparent, raster clip; later
frames overwrite earlier ink where real cells exceed the advance).

## Evidence (run-20261008-164844-b6c11dc8; gcc 16.1.1 == clang 22.1.8; asis FNVs)

| rec/len | font16            | font24            | font30            | font42            |
|---------|-------------------|-------------------|-------------------|-------------------|
| 3404/1  | 8f8a9bd2c27c31ef | 245f59859d553077 | 0f440e2b63fcc5ad | 33dca87000b18c99 |
| 3345/2  | ad31ae29d584bcc1 | ebe1615a242e3300 | caba78b519c43eb6 | 8247722885b89e99 |
|  777/3  | 23f8b8df876f9440 | 1274f580517a792f | c2eceff1dfffe354 | ac9511b05cbe6bd1 |
|  713/4  | d022e0981a416719 | c79a645077e08b11 | 5121bbbc2d12351f | 690c23abec5fb3ed |
|  766/5  | 50575bc89f380257 | b95ed0fd718086f5 | 4cfce86b9d62d04c | 39e267032f4a3112 |
|  704/6  | cf94834e361b8a13 | 082d2182733a3052 | a669fdb3c3b6b2e1 | e9e7c334e31b4ec4 |
|  716/7  | edde003887a6f268 | e34d2cef73c6e4ae | f17c5ac44981a263 | bcdb684975dc32eb |
|  776/8  | 4eb4925bb86a24b6 | 1a4b5c7058d006ac | ad7e4c968d7bc864 | b5b73239414523c5 |
|  686/9  | 2a0340bbf036ae63 | 047feb280726ba36 | d06c0f29bd9851e2 | 4e4b3e35d6eeb5c3 |
|  823/10 | ab5ee52447360588 | b79290c196e1bf64 | 8701b51adeba2930 | 82d698e714562cd6 |
|  731/11 | b3caeedd84adac45 | b599d227f57d0c51 | 7cd0f1844368c313 | 15957209a8a61fc0 |
|  786/12 | 76aa12800b6320d9 | d3136b7e3c3de6d6 | 5b9a3112d72d9f2e | f7f9a835ebd0506d |

All 96 miss rows (12 × SKIP/STOP × 4 fonts): misses == 1, SKIP ==
miss-deleted compose, STOP == prefix; DrawTextA rc == header advance
10/15/19/27, FNV == font_raster on all 48; frame FNVs reproduce the
font-real-pair pins; stable × reruns/gcc/clang; table: evidence.txt.

## Honesty

REAL: strings, fonts, every module.  OURS: the renderer (font_raster
composition + the DrawTextA body) — real glyphs' real pixels placed
deterministically and identically via native and guest paths; PIXEL-
TRUTH vs the ORIGINAL renderer awaits the render-lane comparison.  No
game bytes tracked: record numbers, lengths, metrics, hashes only.

## Reproduce

    python3 tests/glm_wave2/font_real_render_test.py -v
    # READ-ONLY stagings (env FONT_REAL_PAIR_STAGING / FONT_REAL_RENDER_TBL):
    #   build/glm2-font-real-pair/run-001/font + build/glm2-tbl-real-verify/run-001/tbl
