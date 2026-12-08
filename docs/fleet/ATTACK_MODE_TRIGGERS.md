# ATTACK_MODE_TRIGGERS — a real attack mode with nonzero AnimData trigger
# events, animated over the real town (wave 44, glm2-attack-mode-triggers)
Owner: glm2-attack-mode-triggers. Successor to cof-sprite-animate (walk:
all-zero events); composes the landed cof-anim-timeline (144-byte event
convention + corpus-verified parsers) and sprite-over-map (DC6-over-town
blit, town pin a700482d) lanes. Production sources READ-ONLY; real
assets via reflink/extract sandbox (gitignored, no game bytes tracked).
## Animation consumed (real bytes; d2data.mpq, freshly extracted)
COF `data\global\monsters\MP\cof\MPA1HTH.COF` (505 B, sha256 f179e1cc…):
3 layers LA,RA,TR (all ovr=0/eff=5 — opaque, eff never consulted), 18
frames, 8 dirs, ver 20, anim_rate 192, box (-140,136,-191,29); exactly 1
MPA1HTH AnimData record (frames 18, speed 192, bucket 243 == name hash).
COF `MPA2HTH.COF` (770 B, sha256 cca7ee97…): 5 layers LA,RA,S5,S6,TR,
17 frames, 8 dirs, rate 184, box (-152,152,-208,41); 1 MPA2HTH record
(frames 17, speed 184, bucket 244). DC6s `MP{TR,LA,RA}LITA1HTH.DC6`
(523,359/174,043/159,658 B): 8 dirs x 18 frames, dirs match the COF 1:1
(asserted 8 == 8; the dir identity is lane policy, not game math).
## THE TRIGGER TABLES (extracted AND asserted from real AnimData bytes)
144-byte event convention (COF_ANIM_TIMELINE.md): one byte per frame
index, 0 = no event, nonzero = trigger code; events beyond frames_per_dir
all zero (corpus 528/528; re-asserted here); COF keyframes == AnimData
events (corpus 528/528; re-asserted).
    MPA1HTH: frames=18 speed=192 fps=18 (speed*25/256) frame=1333.33 ms
             (256000/speed) cycle=24000 ms (exact); events[144] nonzero:
             frame 6 -> 0x01 (the only one)
    MPA2HTH: frames=17 speed=184 fps=17 frame=1391.30 ms cycle=23652.17 ms;
             events[144] nonzero: frame 7 -> 0x02 (the only one)
WL (the walk lane's animation) has ZERO events — attack modes carry the
real trigger bytes; this lane proves they extract and animate.
## A1 priority phases (real COF table, per (dir, frame))
144 rows (8x18) all permutations of the layer set, 6 distinct orders.
Dir 0: base TR>RA>LA (bottom->top) on frames 0-5/12-17, phase LA>TR>RA
on frames 6-11 — the dir-0 flip ONSET EQUALS the trigger frame 6 (an
observation on real bytes, NOT a game rule: other dirs flip elsewhere —
d1 7..12, d2 8..11, d3 none, d4 8..11, d5 6..12, d6 none, d7 3..4).
A2: every dir constant over its 17-frame cycle, 4 distinct per-dir
orders; dir0 TR>LA>RA>S5>S6. A2 is DATA-tier only: S5/S6 carry
ovr=1/eff=3 (screen blend) — animating A2 opaquely would misdraw the
spell layers, so only its trigger row is claimed.
## Attack sequence + per-frame verification (real tier)
Per-frame decode table: all 18 frames have DISTINCT (w,h,ox,oy) per
layer (e.g. TR f00 49x168@(-17,3), f06 65x131@(-45,-14), f13
71x172@(-31,6)). Union canvas over the cycle: 254x239 at (-140,-178).
Placement (LANE POLICY): attack IN PLACE at the sprite-over-map anchor
(800,448) every frame — no walk path; coverage x[660,914) y[270,509).
N = 18 PPMs = frames_per_dir (one full COF cycle): attack_a1_%02u.ppm,
1616x968, ACT1 palette. Per frame k: production canvas (COF priority
order) == independent hand-rolled oracle (whole-canvas memcmp); the
counterfactual canvas under the OTHER phase row is measured per frame —
12 of 18 frames are order-sensitive (non-vacuous table consumption in
real pixels); the trigger frame 6 flips 42 px (cited pixel: real order
-> 0xac, counter-order -> 0x0f). Production composite == SEQUENTIAL
recompose (pristine town + frame k canvas, hand-rolled loop):
whole-surface memcmp PLUS 9 probes/frame (3 far + 4 sprite-opaque incl.
RGB LUT + 2 transparent; 162 total, >= 8/frame). FNV pins: 54 per-frame
(canvas/composite/PPM) + 3 decode pins (a5072f68, 7e167e9a, 751e805d) +
town pin a700482d; authored tier: 4x3 pins + 86,315 checks.
## Evidence (build/glm2-attack-mode-triggers/, gitignored)
run-001 (gcc) + run-002 (clang): all 18 PPMs byte-identical (cmp); gcc
== clang stdout identical (pins asserted); run-san ASan+UBSan clean
(authored + REAL; san PPMs == gcc PPMs). sandbox/: reflinked town
staging + AnimData.d2 (READ-ONLY); mp/: COF + DC6s via tools/mpq.py.
Reproduce: the build/run header comment in
tests/glm_wave2/attack_mode_triggers_test.c.
## Honesty notes
Frame-sequencing truth is vs the COF/AnimData data (rate facts derived,
not measured — no clock). Trigger-code SEMANTICS (what 0x01/0x02 mean to
the game) stay out of scope. Placement, direction mapping and the dir-0
onset==trigger alignment are lane policy / observations, not game math.
Pixel truth is INTRA-PIPELINE, NOT vs the original renderer; normal
256-color blit, skip 0 — no blend (A1 ovr=0; A2 skipped, not misdrawn).