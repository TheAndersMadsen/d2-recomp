# A2_BLEND_UNIT — the screen-blend animation: MPA2HTH composited FAITHFULLY
# (wave 44 bench #22, glm2-a2-blend-unit)
Owner: glm2-a2-blend-unit. Closes the gap attack-mode-triggers left
honestly open: its A2 pixels were SKIPPED because S5/S6 carry ovr=1/
eff=3 (SCREEN) and misdraw if drawn opaque. This lane consumes the
runtime blend blits (d2r_blend_blit_total/skip0, runtime/src/pl2_shade.c
— READ-ONLY, landed by glm2-shade-blit-promotion) with the REAL ACT1 PL2
screen table, over the same real town (pin a700482d) and anchor policy.
## Assets consumed (real bytes; sandbox reflink-copies + mpq.py extracts)
COF MPA2HTH.COF (770 B, sha256 cca7ee97…): 5 layers LA,RA,S5,S6,TR; 17
frames, 8 dirs, ver 20, rate 184, box (-152,152,-208,41); S5/S6 ovr=1
eff=3, TR/LA/RA ovr=0 eff=5 — re-asserted from the bytes. AnimData
MPA2HTH: speed 184, exactly one event {frame 7 -> 0x02}; keyframes ==
events; fps 17; cycle 23652.17 ms (4352000 % 184 == 32). DC6s (all
8 dirs x 17 frames): MP{TR,LA,RA}LITA2HTH.DC6 (475,408/155,974/150,166
B, staged by the attack lane) + MPS5LITA2HTH.DC6 (400,178 B, sha256
3f3f3565…) + MPS6LITA2HTH.DC6 (406,411 B, sha256 b118484f…), extracted
from d2data.mpq for this lane. ACT1_Pal.PL2 (443,175 B, modern).
## The blend path (what is asserted)
- Draw order = COF priority, dir0 constant TR>LA>RA>S5>S6 (bottom->top;
  all 136 rows permutations; every dir constant over its cycle; 4
  distinct per-dir orders). Policy DERIVED per layer from the COF
  records: ovr!=0 && eff==D2R_COF_EFFECT_SCREEN -> blend; else opaque.
- Opaque layers: d2r_raster_blit transparent-index-0. S5/S6: per-row
  d2r_blend_blit_total(dst_row, src_row, w, pl2.screen) — the blend
  module has no strided/region form yet (documented successor work),
  so the lane adapts row-wise; per-row return sums asserted.
- Screen table facts (asserted from the raw PL2 bytes): row 0 (source
  index 0) IS the identity, so total == skip0 on sprite-transparent
  pixels; proven per frame on real pixels (whole-surface memcmp of the
  two policy variants). Diagonal is NOT identity (self-blend changes
  pixels). 2131/65536 entries leave the source index unchanged.
- Oracle: per frame, the whole 1616x968 composite equals a SEQUENTIAL
  direct-lookup recompose (memcmp) — runtime blit == raw table
  semantics on real A2 pixels. The oracle runs TWICE: blended (seq)
  and opaque-S ablation (seqa); the production opaque ablation equals
  seqa whole-surface too.
- Ablation (blend is LOAD-BEARING): opaque-drawn S5/S6 differs from the
  blended composite on 17/17 frames (3,635..7,277 final-image diff px
  per frame; 94,167 changed S-writes of 95,870 total, 1,703 no-op
  writes). Drawing A2 opaquely IS a misdraw — quantified.
- >= 8 probes/frame (136 total): 3 far + classified sprite probes —
  blend probes assert composite == direct screen-chain == oracle AND
  differ from the ablation; opaque probes assert the plain top-writer.
  RGB LUT relation sampled per frame; PPM read-back byte-verified.
- FNV-1a pins (56 + cross-lane town): frame-0 decodes per layer
  TR/LA/RA/S5/S6 d4d0a3ef/07bef940/91ce3f84/18ae9186/de29febc; per-
  frame composite/ablation/PPM 17x3, e.g. frame 0
  4584529a/b9a9f29f/338e7ff6, trigger frame 7
  5dc1c816/bf9a67c0/c271fe6f, frame 16 7376cb9f/620d6f13/58f3e01a
  (full arrays in the test's PIN_* defaults).
## Honesty labels
Blend = the PL2 TABLE's semantics (row=source/col=background per
d2pal.h; engine operand order = binary-side question). effect 3 ->
screen = the documented transform-group order (cof.h enum), not a
binary-verified consumer. No RGB screen-formula equivalence claimed
(frame-0 cite printed: table (48,44,36) vs ideal (36,44,52)); .dat
palette feeds RGB/PPMs only, blends live in index space. Placement IN
PLACE at (800,448) + direction 0 = lane policy; pixel truth is
INTRA-PIPELINE; trigger CODE semantics out of scope.
## Reproduce
  cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o out \
    tests/glm_wave2/a2_blend_unit_test.c runtime/src/{pl2_shade,cof,\
    animdata,dc6,map_compose,ds1,dt1,tile_blit,raster,palette,d2pal}.c
  ./out                                   # plumbing tier (18 checks)
  ./out REAL <outdir> <DS1> <pal.dat> <Pal.PL2> <4 DT1s> <COF> \
      <AnimData.d2> <TR.dc6> <LA.dc6> <RA.dc6> <S5.dc6> <S6.dc6>
Evidence: build/glm2-a2-blend-unit/{run-001,run-002,run-clang,run-san}
(17 PPMs each, gitignored) + logs; rerun x2 byte-identical, gcc ==
clang stdout, ASan+UBSan clean (san PPMs == run-001); repo_guard clean.
