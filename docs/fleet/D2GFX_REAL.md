# D2GFX_REAL — real-asset tier for the D2Gfx render driver (wave 44)

Lane `glm2-d2gfx-real`. Test `tests/glm_wave2/d2gfx_real_test.c` (extends
the landed synthetic tier `runtime/src/d2gfx_driver_test.c`, untouched).

## Method
The test drives the landed 54-slot native driver exactly as D2Gfx does
(slots through `d2r_dispatch`, __fastcall registers, real guest stack +
return address, ESP/callee-pop balance checked per call; cb0 faked as in
the driver test). Path:

    CreateSurface(3) -> SetPalette(28) -> BeginScene(6) -> DC6 decode
    (dc6.c) + raster.c blits (index 0 transparent) into the driver's
    guest framebuffer -> EndScene(7) -> present(8) via a capturing
    backend; SetPaletteTables(29) + DrawBox(46)/DrawBoxAlpha(47) carry
    the real PL2 LUTs; GetBackBuffer(10) checks RGB readback. Claims
    (invariants + determinism; NOT pixel-truth vs the renderer):
1. Palette-application exactness: every composed present equals, pixel for
   pixel, a direct `d2r_palette_apply` of the same framebuffer with the
   driver's own palette; GetBackBuffer(10) matches the same palette.
2. Transparency integrity: DC6 index 0 never painted; exact background
   census preserved outside the sprites.
3. Determinism: recomposition is byte-identical (reruns, gcc/clang).
4. FNV-1a pins (below); inputs pinned by sha256 (game bytes only under
   gitignored build/). ACT1 pal.dat ≡ ACT1 Pal.PL2 base palette (real
   cross-format identity).
5. Dirty-rect presentation: palette.c batch (weld 8) — previous frame +
   coalesced rects == full-frame apply; flush drives one upload per rect.
Tier A always runs (authored DC6, RLE hand-encoded in-test + authored
palette); Tier B reads `build/glm2-asset-sweep/files` (READ-ONLY,
`D2GFX_REAL_STAGING` override) and SKIPs (exit 0) when absent; drifted
files fail their pins.

## Real inputs (d2data MPQ paths; sha256 head). All 17 frames of every DC6
## re-decode per run; frame-0 FNVs match `build/dc6_test`'s idxhash

| file                                      | bytes   | sha256 head       |
|-------------------------------------------|---------|-------------------|
| data/global/palette/ACT1/pal.dat          | 768     | 92faf0d06039faaf  |
| data/global/palette/Menu0/pal.dat         | 768     | 603d64141cdbcda0  |
| data/global/palette/ACT1/Pal.PL2          | 443 175 | de848a8dfef15e9d  |
| data/global/items/flp2ax.dc6 (17 frames)  | 3 247   | ff472c8243aba424  |
| data/global/items/flpcap.DC6 (17 frames)  | 2 177   | b3d3e1aa69cbc2da  |
| data/global/items/fkpskp.DC6 (17 frames)  | 2 642   | 2b6c935cb0237375  |

## Pins (FNV-1a 32; stable gcc↔clang, across reruns)
composed-authored 4045ed65 · pal-act1 e2383d58 · composed-act1 6c14c2ad ·
pal-menu0 7beb0ea8 · composed-menu0 a544b241 · composed-real e3a1f2fd ·
fill-blend50 == alpha-blend50 ae5ef545 · alpha-blend25 23f3cdc5 ·
dirty-composed 8e0928dd (885246bd authored-SKIP).

## Honesty notes
- Proves the DRIVER's composition discipline over real bytes; pixel-truth
  vs the original 1.14d renderer is the render-lane comparison, not claimed.
- Which real PL2 LUT sits in which driver shift slot is this test's authored
  mapping, not a recovered game fact; the claim is driver == direct LUT
  application for whatever bytes are installed.
- D2CMP cel/tile slots remain the driver test's fakes; sprite blits go
  through raster.c into the driver-owned guest framebuffer. Decode
  evidence is cross-implementation, not visual. `loading/Pal.PL2` is
  sweep-FAIL (unclassified-error); excluded.

## Reproduce (repository root)

    gcc|clang -std=c11 -O0 -g -Wall -Wextra -Werror -pthread -Iruntime/include \
      -o build/glm2-d2gfx-real/d2gfx_real_test tests/glm_wave2/d2gfx_real_test.c \
      runtime/src/{d2gfx_driver,palette,raster,dc6,d2pal,dispatch,cpu,pe_image,address_space}.c
    build/glm2-d2gfx-real/d2gfx_real_test     # 389/389 (SKIP line if no staging)
    D2GFX_REAL_STAGING=/nonexistent <same>    # 106/106 SKIP path, rc 0
    make runtime ; python3 tools/repo_guard.py tree  # green / clean
