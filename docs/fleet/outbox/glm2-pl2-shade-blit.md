# outbox — glm2-pl2-shade-blit (wave 44)

FILES:
- tests/glm_wave2/pl2_shade_blit_test.c — new; authored tier 80,332
  checks (authored 443,175-byte PL2 fixture: 31=identity/0=black light
  LUTs, closed-form blend tables; composed 2x2 town): exhaustive
  per-pixel normal/transparent/blend equality vs table bytes AND
  independent closed-form oracles; shaded-palette commutation
  (apply(pal_shaded, t) == apply(base, shade_blit(t)), byte-exact);
  FNV pins; determinism. REAL tier (opt-in, honest SKIP): real townE1
  compose + real ACT1 Pal.PL2; runtime-asserted real-byte facts (32
  distinct light LUTs; LUT 31 identity; lut[k][0]==0; aggregate
  (R+G+B) strictly increasing in k; blend diagonals identity; blend
  API rows == raw offsets, all 256 rows x 3 tables); 8 levels x
  3,128,576 probes = 25,028,608 per-pixel checks, all == direct
  lookup; transparent L12 over 0x2A sky + blend25/50/75 skip0 over
  the shaded town, exhaustive vs raw PL2 bytes; 11 PPMs + FNVs.
- docs/fleet/PL2_SHADE_BLIT.md — new (67 lines); pipeline, contracts,
  acceptance metric, pin table, honesty notes, reproduction.
- docs/fleet/status/glm2-pl2-shade-blit.md — new; lane status.
- docs/fleet/outbox/glm2-pl2-shade-blit.md — this file.

Read-only inputs, unchanged: map_compose.c/.h, ds1.c/.h, dt1.c/.h,
tile_blit.c/.h, raster.c/.h, palette.c, video_driver.h, d2pal.c/.h,
Makefile. Evidence tree: build/glm2-pl2-shade-blit/ (sandbox staged
via cp --reflink=always from build/glm2-asset-sweep; run-001..003,
run-san; gitignored).

VERIFY (repo root; real output pasted in the lane report):
- ./build/glm2-pl2-shade-blit/psb_gcc and psb_clang (authored tier):
  `pl2_shade_blit: PASS (80332 checks)` — identical both compilers.
- psb_{gcc,clang} REAL <outdir> <sandbox files>: `pl2_shade_blit
  smoke: OK`; run-002 (gcc) + run-003 (clang) enforce every pin;
  run-001 == run-002 == run-003 PPMs byte-identical (cmp); in-process
  rerun (compose + L07 + blend50) byte-identical (x2 stable).
- ASan/UBSan (both compilers, detect_leaks=1): authored PASS 80332,
  REAL OK.
- make poc test runtime -> exit 0 (32 runtime PASS rows, 0 FAIL).
- python3 tools/repo_guard.py tree -> clean (0 violations).

KEY FACTS (byte-truth, probed from the real ACT1 Pal.PL2 then pinned):
- Light-level group = 32 LUTs, ALL distinct; LUT 31 == identity (full
  bright at the TOP index), LUT 0 darkest; lut[k][0] == 0 for all k;
  aggregate mapped (R+G+B) strictly increases with k. Per-entry
  monotonicity does NOT hold (18 nearest-index violations) — asserted
  only in aggregate.
- Blend 25/50/75 diagonals (src==dst) are the identity; blend API
  rows match raw offsets 0x03500/0x13500/0x23500 for all rows.
- Mission metric: 1,564,288 pixels x 8 levels, index + RGB == direct
  table lookup, exhaustively (>= 128 x >= 5 required).
- Cross-lane: L31 frame == town_palette's plain-apply frame
  byte-for-byte (identity LUT): idx a700482d == map_compose pin,
  rgb db0743e9, ppm fd31c706 == town_palette pins.

NOTES:
- Honest labeling: NORMAL = total LUT (no transparency, like
  d2r_palette_apply); TRANSPARENT = src==0 keeps dst (sprite-draw
  policy); blend total vs skip0 both implemented, both labeled. The
  blend row=src/col=dst operand order is the documented d2pal.h
  layout verified against raw bytes; the original engine's operand
  order is NOT claimed (binary-side question).
- Pixel-truth vs the original renderer's lighting is NOT claimed;
  this lane proves our blits implement the real tables exactly on
  real composed town bytes, deterministically.

PROPOSALS (files I do not own):
1. runtime/src/tile_blit.c or a new runtime/src/shade_blit.c: promote
   shade_blit_normal/transparent + blend total/skip0 (whole-surface
   forms are tested here; region/clipping forms would follow
   tile_blit's rect pattern). The light model applies per-frame, so a
   surface-wide entry point is the natural first shape.
2. runtime/include/d2r/d2pal.h (successor): expose D2R_PL2_LIGHT_BITS
   (= 32) and an identity-level constant, plus a doc note that LUT 31
   is the identity and per-entry ramps are not monotone (nearest-
   index artifacts) — both are byte-facts useful to callers.
3. map_compose successor: compose stats could report distinct nonzero
   pixels (here 317,215 of 1,342,110 writes) — transparent/blend
   blitters need that count, and today each caller recounts.
4. Video-driver owner: the shaded frames (PPMs under
   build/glm2-pl2-shade-blit/run-003/) are frame-ready RGB32; feeding
   them through upload_indices would show the town at night on screen.

NEXT: render-lane comparison for lighting pixel-truth (needs a
reference frame from the original renderer); or promote the blits
(PROPOSALS 1) and have the boot lane apply L12 shading to the live
town surface.
