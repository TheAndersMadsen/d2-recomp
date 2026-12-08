# status — glm2-d2gfx-real (wave 44)

Lane: real-asset tier for the native D2Gfx render driver — real swept
palettes + real DC6 frames through the landed 54-slot driver's
composition path. 2026-10-08.

## State: DONE (389/389 checks, gcc + clang, real tiers active)

- Test: `tests/glm_wave2/d2gfx_real_test.c` (907 lines, C11,
  `-Wall -Wextra -Werror` clean under gcc AND clang; ASan/UBSan clean at
  -O1). Manual link set (driver + palette + raster + dc6 + d2pal +
  dispatch + cpu + pe_image + address_space) documented in the file
  header and docs/fleet/D2GFX_REAL.md — it deliberately does NOT sit in
  the `runtime/src/*_test.c` wildcard, so it can never block a sibling.
- Tier A (always): authored RLE-exact DC6 + authored palette through
  CreateSurface/SetPalette/BeginScene/present; exactness vs
  `d2r_palette_apply`, transparency census, determinism, pins.
- Tier B (real): ACT1 + Menu0 `pal.dat`, ACT1 `Pal.PL2` (443 175 B,
  base palette ≡ ACT1 pal.dat — real cross-format identity), PL2
  blend25/blend50 through SetPaletteTables(29) + DrawBox(46)/
  DrawBoxAlpha(47); three census-decoded item DC6s
  (flp2ax/flpcap/fkpskp, 17 frames each, all frames re-decode per run,
  frame-0 FNVs == `dc6_test`'s independent idxhash) composed with the
  real ACT1 palette; GetBackBuffer(10) RGB exactness.
- Dirty-rect tier: palette.c batch (weld 8) — previous frame + coalesced
  rects == full-frame apply; weld + flush-to-backend counted.
- 14 FNV-1a pins embedded; inputs pinned by sha256 in
  docs/fleet/D2GFX_REAL.md (hashes only, no game bytes in git).
- SKIP-with-message + exit 0 when the sweep staging is absent
  (`D2GFX_REAL_STAGING` override; 106/106 on the SKIP path).
- Build green: `make runtime` rc=0, 29/29 PASS incl.
  `d2gfx_driver_test: 365/365`; `repo_guard.py tree` clean.

## Not done / next

- Pixel-truth vs the original renderer (render-lane comparison) is the
  declared successor claim; this tier pins invariants + determinism only.
- The cel/tile slots still compose through the driver test's D2CMP fakes;
  wiring lifted D2CMP blitters into this harness would extend the tier to
  CelDraw(33) with real frames.
