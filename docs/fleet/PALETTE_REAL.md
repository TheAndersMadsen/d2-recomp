# Palette stack vs REAL assets — the 36-sweep verification tier

Lane: wave 44 `glm2-palette-real` (2026-10-08). The palette decoders
(`runtime/src/d2pal.c` DAT/PL2 incl. the classic variant, `palette.c` LUT
application) landed on authored fixtures; this lane runs the same shipped,
unmodified code over every real palette from the full asset sweep:
**19 x `pal.dat` + 17 x `Pal.PL2` = 36/36 loaded**, gcc and clang builds
agreeing (`tests/glm_wave2/palette_real_test.py`: embedded C harness,
`-std=c11 -O2 -Wall -Wextra -Werror`, unique dirs in
`build/glm2-palette-real/run-*`).

## Evidence (FNV = FNV-1a 32 over the decoded 256-entry RGB triple stream;
## pal = tables via the bounds-checked API; equal dat/pl2 FNV = cross-check)

| family | dat FNV (dist) | pl2 bytes | pl2 FNV (dist, pal) | sha12 dat/pl2 |
|---|---|---|---|---|
| ACT1 | f9beb70a (256) | 443,175 | f9beb70a (256, 1202) | 92faf0d06039 / de848a8dfef1 |
| ACT2 | 04291c5e (256) | 443,175 | 04291c5e (256, 1202) | 99daf77b200f / 29f8b8f8b638 |
| ACT3 | efb09616 (256) | 443,175 | efb09616 (256, 1202) | 0be88ec4271c / 53aaf8e15a63 |
| ACT4 | 411fb6f6 (256) | 443,175 | 411fb6f6 (256, 1202) | 4f179e231870 / 535ff49fda8c |
| ACT5 | c0dc7306 (256) | 443,175 | c0dc7306 (256, 1202) | a604530a967a / cdc505787f5a |
| EndGame | 364c4162 (256) | 443,175 | 364c4162 (256, 1202) | 487918252a00 / 16c94f9ca973 |
| Menu0 | 9892a6f2 (248) | 443,175 | 9892a6f2 (248, 1202) | 603d64141cdb / 2442b42a3a56 |
| STATIC | 30ab4b3e (34) | — none — | — | cccab97f73e8 / — |
| Sky | 7b091766 (256) | 443,175 | 7b091766 (256, 1202) | 09962ed74b27 / f4f3099ae403 |
| Trademark | bc559aee (256) | 443,175 | bc559aee (256, 1202) | a5dd9cce176b / 8e7afa037b94 |
| Units | 75db6312 (226) | — none — | — | 03bad2cfac7b / — |
| fechar | cc87af5e (256) | 443,175 | cc87af5e (256, 1202) | 98a41c07b40e / dfc21ef80345 |
| loading | 5c31e77a (255) | **442,916 classic** | 5c31e77a (255, 1201) | eb1bd7437121 / 50824c1b9513 |
| menu1 | 34151492 (256) | 443,175 | 34151492 (256, 1202) | 96b3f53db62b / fac66f60622a |
| menu2 | af53f326 (81) | 443,175 | af53f326 (81, 1202) | cd5450e24392 / bbe549115f88 |
| menu3 | a7d296be (256) | 443,175 | a7d296be (256, 1202) | 082a667fe592 / 3bfc8d4cf0bb |
| menu4 | ee7a34d2 (256) | 443,175 | ee7a34d2 (256, 1202) | 9bddca067659 / 8e295548b35e |
| (d2exp/) ACT5 | e9b14311 (256) | 443,175 | e9b14311 (256, 1202) | cfbf6536791a / f8d27569a4d8 |
| (d2exp/) EndGame2 | 85367c62 (256) | 443,175 | 85367c62 (256, 1202) | b9ec8088d4c9 / 89917d40319d |

## Findings

- **Sizes exact; classic variant real:** every DAT = 768 B; every PL2 =
  443,175 (LoD, 16) or 442,916 (classic, 1 = `...\palette\loading\
  Pal.PL2`, sha 50824c1b... matching PAL_DS1_VARIANTS.md); classic
  parses with 12 text shifts (13th rejected NULL by `d2r_pl2_lut`),
  tables ending exactly at EOF, all 1201 reachable tables clean.
- **DAT-vs-PL2 cross-check (documented, not forced):** DAT (unit
  palette, B,G,R per d2pal.c) and PL2 (level-palette transform, base
  R,G,B,00) are different structures, never byte-compared; decoded to
  RGB they are color-identical in all 17 families with both files
  (17/17 FNV matches), corroborating both byte orders; STATIC/Units DAT-only.
- **No all-zero palettes; sane ends:** all 36 have non-zero colors
  (distinct 34-256, all >= 16); ACT1 entry 0 = 0,0,0, entry 255 =
  255,255,255. Each PL2 has exactly 3 all-zero tables (hue[98],
  text_shift[0]/[6] - color 6 = 000000 black) + zero blend25 row 98.
- **Roundtrip + floors:** `d2r_palette_apply` over a seeded 65,536-entry
  authored pattern: one apply-FNV per palette across 2 reruns x 2
  compilers, self-consistent per pixel (36/36); 767-B DAT / 442,915-B
  PL2 prefixes rejected cleanly (TRUNCATED, no borrowed pointers).

## Method / honesty

Decode tier + structural invariants + LUT-apply determinism only; NOT
pixel-verified rendering (dt1-pixel-tier / celview own that). No Blizzard
bytes in tracked files (hashes/counts only; palette bytes stay in the
read-only gitignored sweep tree); decoders compiled as-is; no boot, no
git writes. Sweep state.json predates the classic-PL2 fix (run-001
records loading FAIL); 17/17 here is post-fix evidence.

## Reproduce

    python3 tests/glm_wave2/palette_real_test.py -v  # 10 tests; real
    # tier SKIPs when the extraction is absent; evidence per run dir
