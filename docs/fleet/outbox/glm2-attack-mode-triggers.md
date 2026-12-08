# glm2-attack-mode-triggers — final report (wave 44)

## FILES

- tests/glm_wave2/attack_mode_triggers_test.c (NEW; authored tier 86,315
  checks + REAL attack-sequence smoke; embedded fixture encoders for COF/
  AnimData/DC6/DT1/DS1; consumes shipped cof.c/animdata.c/dc6.c/
  map_compose.c/ds1.c/dt1.c/tile_blit.c/raster.c/palette.c/d2pal.c
  READ-ONLY). Not under make test/runtime (lane-test convention).
- docs/fleet/ATTACK_MODE_TRIGGERS.md (NEW; exactly 70 lines).
- docs/fleet/status/glm2-attack-mode-triggers.md (NEW).
- docs/fleet/outbox/glm2-attack-mode-triggers.md (this file).
- build/glm2-attack-mode-triggers/ (gitignored): sandbox (reflinked town
  staging + animdata.d2), mp/ (MPA1HTH.COF, MPA2HTH.COF, 3 A1 DC6s via
  tools/mpq.py), run-001 + run-002 (18 PPMs each) + run-san, binaries +
  stdout logs. No shared/runtime/Makefile files touched; no git writes;
  repo_guard clean.

## VERIFY

    $ cc ... -o out tests/glm_wave2/attack_mode_triggers_test.c cof.c \
        animdata.c dc6.c map_compose.c ds1.c dt1.c tile_blit.c raster.c \
        palette.c d2pal.c          # gcc 16.1.1 AND clang 22.1.8, clean
    $ ./out
    attack_mode_triggers trigger table XXA1HTH: frames=4 speed=128 fps=12
      ... events[144] nonzero: 2->0x07
    attack_mode_triggers: authored attack tier PASS (86315 checks; N=4
      frames from the COF/AnimData timeline, attack IN PLACE at (32,16))
    attack_mode_triggers: PASS (86315 checks)

    $ ./out REAL run-001 <sandbox args>        # and run-002, and clang
    attack_mode_triggers: town index fnv1a=a700482d (pin a700482d,
      cross-lane)
    attack_mode_triggers trigger table MPA1HTH: frames=18 speed=192 fps=18
      (speed*25/256) frame=1333.33 ms (256000/speed) cycle=24000 ms
      (exact); events[144] nonzero: 6->0x01
    attack_mode_triggers trigger table MPA2HTH: frames=17 speed=184 fps=17
      frame=1391.30 ms (256000/speed) cycle=23652.17 ms; events[144]
      nonzero: 7->0x02
    attack_mode_triggers priority: 144 rows (8 dirs x 18 frames) all
      permutations of the layer set; 6 distinct order(s); dir0/frame0
      draw order (bottom->top): TR RA LA
    attack_mode_triggers A1 dir0: base TR>RA>LA frames 0-5/12-17, phase
      LA>TR>RA frames 6-11; phase onset 6 == trigger frame 6 (dir-0
      observation; other dirs: d0 6..11 d1 7..12 d2 8..11 d3 none
      d4 8..11 d5 6..12 d6 none d7 3..4)
    attack_mode_triggers: attack: token MP mode A1 HTH, dir 0 (of 8; the
      only direction implemented), N=18 frames (= frames_per_dir, one
      full COF cycle), union canvas 254x239 at (-140,-178)
    attack_mode_triggers: frame  0: anchor ( 800, 448) canvas
      fnv1a=74140a1f composite fnv1a=944784ac ppm fnv1a=917973ba
      probes=9   [... 17 more, all pins asserted]
    attack_mode_triggers trigger frame 6: real order LA>TR>RA vs base
      TR>RA>LA — 42 px provably flip
    attack_mode_triggers: 18 frames, 162 probe pixels (>= 8/frame), each
      frame vs sequential town+canvas recompose (full memcmp + probes);
      12 of 18 frames are order-sensitive under the two COF phase rows
    attack_mode_triggers smoke: OK

    rerun: cmp run-001/*.ppm run-002/*.ppm — all 18 byte-identical;
    gcc == clang stdout identical (minus the smoke: line); ASan+UBSan
    clean (authored + REAL); run-san PPMs == run-001 PPMs.

    $ make poc test runtime ; echo exit=$?     # exit=0 (all suites PASS)
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

## STATUS

done — first ATTACK-mode animation with real nonzero AnimData trigger
events: MPA1HTH (18 frames @ speed 192) fires code 0x01 on frame 6 and
MPA2HTH (17 @ 184) fires 0x02 on frame 7 — both extracted AND asserted
through the shipped parsers, with the cof-anim corpus invariants (events
beyond fpd zero, keyframes == events, rate == speed) re-asserted on
monster rows newly outside that corpus. A1 animated over the real town
at one fixed position: 18 PPMs, per-frame sequential-recompose equality,
162 probes, 57 real FNV pins; the dir-0 priority phase flip (onset ==
trigger frame 6) is proven non-vacuous in real pixels (12/18 frames
order-sensitive; 42-px flip at the trigger frame). Rerun x2
byte-identical; gcc==clang; sanitizers clean. Honest labels: trigger
CODE semantics out of scope; placement/direction/dir-0-alignment = lane
policy / observations; pixel truth intra-pipeline; A2 characterized at
the data tier only (S5/S6 screen blend out of scope — skipped, not
misdrawn).

## PROPOSALS

1. d2r_cof_parse/d2r_animdata_parse reuse contract (third repeat):
   memset-on-entry in cof.c/animdata.c/dc6.c parse() would remove the
   footgun my harness also worked around (memset at every call site;
   shared files untouched).
2. unitcomp/successor lane: A2 (MPA2HTH) is a ready-made 5-layer test
   case for blend-table compositing — its S5/S6 layers (ovr=1, eff=3
   screen) plus 3 opaque layers exercise both paths in one animation;
   the 5 A2 DC6s are already identified (S1/S5/S6 confirmed present in
   d2data.mpq).
3. Trigger semantics: the extracted codes (A1 frame 6 -> 0x01, A2
   frame 7 -> 0x02) align with the community-documented convention
   (1 = attack event, 2 = other/skill) — a future RE lane could pin the
   consumer in D2Game/D2CMP to close the loop from data to behavior.

## NEXT

Extend the trigger table across monster tokens (A1/A2/A3/SQ modes for
other d2data.mpq monsters) to a corpus sweep through the same harness,
or stage A2 through unitcomp once blend tables land to animate the spell
layers faithfully.
