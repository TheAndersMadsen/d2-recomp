# glm2-cof-sprite-animate — final report (wave 44)

## FILES

- tests/glm_wave2/cof_sprite_animate_test.c (NEW; authored tier 86,293
  checks + REAL walk-sequence smoke; embedded fixture encoders for COF/
  AnimData/DC6/DT1/DS1; consumes shipped cof.c/animdata.c/dc6.c/
  map_compose.c/ds1.c/dt1.c/tile_blit.c/raster.c/palette.c/d2pal.c
  READ-ONLY). Not under make test/runtime (lane-test convention).
- docs/fleet/COF_SPRITE_ANIMATE.md (NEW; 66 lines).
- docs/fleet/status/glm2-cof-sprite-animate.md (NEW).
- docs/fleet/outbox/glm2-cof-sprite-animate.md (this file).
- build/glm2-cof-sprite-animate/ (gitignored): sandbox (reflinked town
  staging + mpq extractions), run-001 + run-002 (13 PPMs each),
  run-san, walk_strip.png (visual), binaries + logs. No shared/runtime/
  Makefile files touched; no git writes; repo_guard clean.

## VERIFY

    $ cc ... -o out tests/glm_wave2/cof_sprite_animate_test.c cof.c \
        animdata.c dc6.c map_compose.c ds1.c dt1.c tile_blit.c raster.c \
        palette.c d2pal.c          # gcc 16.1.1 AND clang 22.1.8, clean
    $ ./out
    cof_sprite_animate: authored walk tier PASS (86293 checks; N=4 frames
      from the COF/AnimData timeline, 4 walk positions)
    cof_sprite_animate: PASS (86293 checks)

    $ ./out REAL run-001 <sandbox args>        # and run-002, and clang
    cof_sprite_animate: town index fnv1a=a700482d (pin a700482d, cross-lane)
    cof_sprite_animate timeline MPWLHTH: COF frames_per_dir=13 dirs=8
      anim_rate=184 == AnimData frames=13 speed=184; fps=17
      (speed*25/256), frame=1391.30 ms (256000/speed), cycle=18086.96 ms
    cof_sprite_animate priority: 104 rows (8 dirs x 13 frames) all
      permutations of the layer set; 4 distinct order(s); dir0/frame0
      draw order (bottom->top): LA RA TR
    cof_sprite_animate: walk: token MP mode WL HTH, dir 0 (of 8; the only
      direction implemented), N=13 frames (= frames_per_dir, one full
      COF cycle), union canvas 147x197 at (-81,-137)
    cof_sprite_animate: frame  0: anchor ( 800, 448) canvas fnv1a=a712e717
      composite fnv1a=3c9671fc ppm fnv1a=2056d72e probes=9   [... 12 more]
    cof_sprite_animate: 13 frames, 117 probe pixels (>= 8/frame), each
      frame vs sequential town+canvas recompose (full memcmp + probes)
    cof_sprite_animate smoke: OK

    rerun: cmp run-001/*.ppm run-002/*.ppm — all 13 byte-identical;
    gcc == clang stdout identical; ASan+UBSan clean (authored + REAL).

    $ make poc test runtime ; echo exit=$?     # exit=0 (all suites PASS)
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

## STATUS

done — first animated unit traversal over the real town render: real
COF timeline (MPWLHTH 13 frames @ 184) selects the frames; real per-frame
DC6 decodes (TR/LA/RA, per-frame sizes/offsets vary); real COF priority
table orders the blits (dir-0 LA>RA>TR — supersedes the sprite lane's
documented guess); 13 PPMs at 13 walk positions; per-frame sequential-
recompose equality + 42 FNV pins; rerun x2 byte-identical; gcc==clang;
sanitizers clean. Honest labels: frame sequencing vs COF/AnimData data;
placement/walk path/direction mapping = lane policy; pixel truth
intra-pipeline, NOT vs the original renderer.

## PROPOSALS

1. d2r_cof_parse reuse contract (repeat of cof-anim's): my harness hit
   `free(): invalid pointer` passing fresh stack structs — memset-on-entry
   in cof.c/animdata.c/dc6.c parse() would remove the footgun (I memset
   at every call site instead; shared files untouched).
2. unitcomp/successor lane: the same harness can swap the 3-component
   canvas for d2r_uc_compose once DC6-backed layers load through it
   (today unitcomp resolves DCC-side paths; MP WL ships DC6s).
3. bench #6 town-postcard: this lane's frame k=0 (composite pin
   3c9671fc) is a ready-made map+sprite layer for the one-frame town
   postcard; text + UI panel + PL2 shade would complete it.

## NEXT

Stage MP A1/A2 attack modes the same way (COF + DC6 pairs already exist
in d2data.mpq) to animate trigger events (AnimData events are all-zero
for WL; attack modes carry real trigger bytes), or hand frame k=0 to the
town-postcard lane as the sprite layer.
