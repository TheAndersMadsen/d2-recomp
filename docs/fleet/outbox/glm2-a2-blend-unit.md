# glm2-a2-blend-unit — final report (wave 44, bench #22)

## FILES

- tests/glm_wave2/a2_blend_unit_test.c (NEW; plumbing tier 18 checks
  over the runtime blend blits vs a closed-form authored table + REAL
  tier: full MPA2HTH cycle through d2r_blend_blit_total + the real
  ACT1 PL2 screen table; consumes runtime/src/{pl2_shade,cof,animdata,
  dc6,map_compose,ds1,dt1,tile_blit,raster,palette,d2pal}.c READ-ONLY).
  Standalone lane test (not under make test/runtime — lane convention).
- docs/fleet/A2_BLEND_UNIT.md (NEW; exactly 70 lines).
- docs/fleet/status/glm2-a2-blend-unit.md (NEW).
- docs/fleet/outbox/glm2-a2-blend-unit.md (this file).
- build/glm2-a2-blend-unit/ (gitignored): sandbox/ (reflink copies from
  the attack-mode + shade-promotion sandboxes + fresh mpq.py extracts
  MPS5LITA2HTH.DC6 / MPS6LITA2HTH.DC6), run-001/run-002/run-clang/
  run-san (17 PPMs each), logs, binaries. No shared/runtime/Makefile
  files touched; no git writes.

## VERIFY

    $ cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o out \
        tests/glm_wave2/a2_blend_unit_test.c runtime/src/pl2_shade.c \
        cof.c animdata.c dc6.c map_compose.c ds1.c dt1.c tile_blit.c \
        raster.c palette.c d2pal.c          # gcc 16.1.1 AND clang 22.1.8, clean
    $ ./out
    a2_blend_unit: plumbing PASS (18 checks)
    a2_blend_unit: PASS (18 checks; real tier: ./out REAL <args>, ...)

    $ ./out REAL run-001 <sandbox args>       # and run-002/clang/run-san
    a2_blend_unit: town index fnv1a=a700482d (pin a700482d, cross-lane)
    a2_blend_unit: screen table: row0 identity, diagonal non-identity;
      2131/65536 entries leave the source index unchanged
    a2_blend_unit: COF MPA2HTH.COF: 770 B, layers=5 frames_per_dir=17
      dirs=8 ver=20 rate=184 box=(-152,152,-208,41)
      [S5/S6 ovr=1 eff=3; TR/LA/RA ovr=0 eff=5 — asserted]
    a2_blend_unit trigger table MPA2HTH: frames=17 speed=184 fps=17 ...
      cycle=23652.17 ms; events[144] nonzero: 7->0x02
    a2_blend_unit priority: 136 rows ... 4 distinct per-dir orders;
      dir0 bottom->top: TR>LA>RA>S5>S6
    a2_blend_unit: dc6 S5 ...: 400178 B, 8 dirs x 17 frames  [+S6, TR, LA, RA]
    a2_blend_unit frame 0 blend cite: screen[ac*256+b6] -> f5; table RGB
      (48,44,36) vs ideal RGB-screen (36,44,52) — characterization only
    a2_blend_unit: frame  0: nz TR/LA/RA/S5/S6  2974/ 1025/  657/ 2440/
      2330 blend px 4770 (noop 7, changed 4763) ablation-diff 4763 comp
      fnv1a=4584529a abl fnv1a=b9a9f29f ppm fnv1a=338e7ff6 probes=8
      [... 16 more frames; trigger frame 7: comp 5dc1c816, blend px 8183]
    a2_blend_unit: 17 frames, 136 probe pixels (>= 8/frame), each frame
      whole-surface == sequential direct-lookup recompose; total==skip0
      proven per frame; ablation: opaque-drawn S5/S6 differs on 17/17
      frames; 94167 changed S-writes of 95870 (1703 no-op writes)
    a2_blend_unit REAL: OK

    rerun x2: run-001 vs run-002 stdout byte-identical (cmp) and all 17
    PPMs cmp-identical; gcc == clang stdout + PPMs; ASan+UBSan clean
    (exit 0, leak detection on), run-san PPMs == run-001.

    $ make poc test runtime ; echo exit=$?     # exit=0
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

## STATUS

done — the first faithful SCREEN-blend unit animation on real assets:
MPA2HTH's 3 opaque layers plus S5/S6 composited through the runtime
d2r_blend_blit_* with the REAL PL2 screen table at their COF priority
slots; every frame whole-surface == a sequential direct-lookup
recompose (and == the skip0 policy variant, row-0 identity); ablation
proves the blend is load-bearing (opaque draw differs on all 17
frames, thousands of px each — the attack lane's skip was justified,
now quantified); 136 probes, 56 FNV pins + town pin, rerun/compiler/
sanitizer-identical. Honest labels: blend = PL2 table semantics (row=
src/col=bg; engine operand order unverified); effect 3 -> screen =
documented transform-group order, not binary-verified; no RGB screen-
formula equivalence claimed (characterization printed); placement/dir0
= lane policy; intra-pipeline pixel truth.

## PROPOSALS

1. runtime/src/pl2_shade.c (owner: shade-blit-promotion, terminal):
   add a strided/region blend form (dst pitch + rect), e.g.
   d2r_blend_blit_skip0_rect — this lane had to adapt row-wise; the
   per-row contract is proven here on real pixels, so a region form is
   a mechanical promotion.
2. d2r_cof draw-effect consumers (successor RE lane): pin the binary's
   effect->table mapping (is eff 3 the 0x33500 screen group?) and the
   blend operand order (row=src vs col=src) in D2CMP/D2Gfx — both are
   documented-convention here, not binary-verified.
3. cof-sprite-animate/unitcomp successor: A2-style blended layers over
   a WALKING unit (walk + attack interleave) would exercise the
   timeline-join + blend path together; assets already staged in this
   lane's sandbox (reflink from build/glm2-a2-blend-unit/sandbox).

## NEXT

Dir sweep: extend the blend verification beyond dir 0 (the COF priority
constancy per dir is already asserted; the per-dir union boxes and pins
would pin all 8 facings), or fold A2 into the town-postcard capstone as
the first blended unit render.
