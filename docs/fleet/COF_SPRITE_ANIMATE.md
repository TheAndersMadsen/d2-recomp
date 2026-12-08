# COF_SPRITE_ANIMATE — a COF-timed unit walking over the real town (wave 44)
Owner: glm2-cof-sprite-animate. Composes the landed cof-anim-timeline
(timeline facts + corpus-verified parsers) and sprite-over-map
(DC6-over-town blit, town pin a700482d) lanes. Production sources
READ-ONLY; real assets via reflink sandbox (gitignored, no game bytes
tracked).
## Animation consumed (real bytes; the frame-selection source)
COF `data\global\monsters\MP\cof\MPWLHTH.COF` (d2data.mpq, 380 B): 3
layers (TR, LA, RA), frames_per_dir 13, 8 dirs, ver 20, anim_rate 184,
box (-85,86,-161,20), all-zero keyframes. AnimData: exactly 1 MPWLHTH
record (frames 13, speed 184, no events). MPWLHTH is OUTSIDE the
cof-anim corpus (d2char chars + 2 FA rows); this lane newly verifies it
through the same shipped parsers, re-asserting the corpus invariants
cited from COF_ANIM_TIMELINE.md: C-vs-Python field agreement 528/528
(parser trust), anim_rate == AnimData speed 528/528 (184 == 184 here),
COF frames == frames_per_dir 528/528 (13 == 13), priority rows = layer
permutations 528/528 (104/104 rows here). Rate model (cof-anim
timeline-shape row): fps = speed*25/256 = 17, frame = 256000/184 =
1391.30 ms, cycle = 18086.96 ms. DC6s `MP{TR,LA,RA}LITWLHTH.DC6`: 8
dirs x 13 frames each (dirs match the COF 1:1 — 8-dir monster token);
per-frame sizes/offsets vary (real walk bob). Full-cycle union canvas
147x197 at (-81,-137).
## Direction honesty
Only COF/DC6 DIRECTION 0 is implemented. The COF dir d <-> DC6 dir d
identity is lane policy for 8-dir tokens (both asserted 8), not verified
game math. Evidence printed: the 104 priority rows hold 4 distinct
orders — dir 0 LA>RA>TR, dirs 1-3 RA>TR>LA, dir 4 RA>LA>TR, dirs 5-7
LA>TR>RA. Dir-0 order LA,RA,TR (TR on top) is the REAL COF priority
table — it supersedes sprite-over-map's documented TR,LA,RA guess.
## Walk sequence + per-frame verification
Bottom-left anchoring (sprite-over-map rule). Anchor_k = (800+16k,
448+8k), k = 0..12: one iso cell along +j per animation frame from the
sprite lane's anchor (800,448) — 13 positions (>= 4). N = 13 PPMs =
frames_per_dir (one full COF cycle): walk_%02u.ppm, 1616x968, ACT1
palette applied; walk_strip.png = frames 0/4/8/12 crops (visual).
Per frame k: production canvas (priority-ordered raster_blit) ==
independent hand-rolled oracle (whole-canvas memcmp); production
composite == SEQUENTIAL recompose (pristine town + frame k's canvas via
a hand-rolled pixel loop): whole-surface memcmp PLUS 9 probes (far /
sprite-opaque incl. RGB LUT / transparent; 117 total, >= 8/frame).
Whole-surface FNV pins per frame: canvas (a712e717, ...), composite
index (3c9671fc, ...), PPM file (2056d72e, ...) — 39 walk pins + 3
dir0/frame0 decode pins + town pin a700482d (cross-lane). Authored tier
(never skips): COF with PER-FRAME rotating priority rows + AnimData + 3
DC6s over the 2x2 town; per-frame index marks prove sequencing ((0,0) =
0x10+k), overlap winner flips prove per-frame priority consumption
((5,3) = 30,11,22,33 by frame); 86,293 checks; in-process double run
byte-identical.
## Evidence (build/glm2-cof-sprite-animate/, gitignored)
run-001 + run-002: all 13 PPMs byte-identical across the two gcc runs
(cmp); gcc == clang stdout identical (pins asserted); run-san ASan+UBSan
clean (authored + REAL). sandbox: reflink-copied town staging (sprite
lane's sandbox, READ-ONLY), animdata.d2 (w13 tree), COF + 3 DC6s freshly
extracted via tools/mpq.py. Reproduce: build/run header comment in
tests/glm_wave2/cof_sprite_animate_test.c (`./out` authored PASS;
`./out REAL <outdir> <town assets...> <MPWLHTH.COF> <AnimData.d2>
<MP{TR,LA,RA}LITWLHTH.DC6>` smoke OK).
## Honesty notes
Frame-sequencing truth is vs the COF/AnimData data (cycle order; rate
facts derived, not measured — no clock). Walk path, direction mapping
and canvas union are lane policy. Pixel truth is INTRA-PIPELINE, NOT vs
the original renderer. Normal 256-color blit, skip 0 — no shading/blend
(stock COF ovr=0; eff=5 never consulted). MP has no HD/LG/SH WL files
in d2data.mpq — the staged TR/LA/RA trio is everything that exists for
the walk mode; TR carries the visual bulk.
