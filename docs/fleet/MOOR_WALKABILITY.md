# MOOR_WALKABILITY — the camp-approach walkability derivation (run16 lane)

Status: 2026-10-13, implementation sub-agent, branch
`t3/configure-recurring-scheduler-tick`. Resolves the run15 blocker: *"the
camp approach crosses ground with ZERO walkable cells at x>=47 in the
townN1 decode — the exterior moor strip is unmasked"* (RUN3_SESSION,
run15 outcome).

## TL;DR

The strip x>=47 was never townN1 ground. The played Rogue Encampment is a
stamp composite (impl-walkfix REPORT, wave 44) and the camp approach — the
ground between the palisade and the gate notch, where every approach leg
since run12 has marched — is **townE1.ds1 ground**: a style-0 g-band that
decodes **walkable** under the proven walkscan model, overlaid at stamp
offset **(26,0)**. With that overlay, an A* on the composed mask routes the
gate notch (46,17) to the arch base (26,15) over exactly the corridor cells
runs 12–15 proved, and routes the certified E2 landing (52.1,14.1) to the
arch in 27 cells. The derived route is scripted in
`build/w82-run3/input-run16.txt` (gitignored; carried verbatim in
RUN3_SESSION's next entry pattern — the runnable copy is the file).

## Step 1 — which moor tiles exist, and which ones matter

- **The Blood Moor tileset family IS in the repo**:
  `build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/OUTDOORS/`
  (blank/border/bridge/cairn/cliff1/cliff2/corner/cottages/fence/objects/
  Outdoor1/pond/puddle/river/ruin/stones/stonewall/swamp/tome/tower/towerb/
  treegroups .dt1 + the wild1..9.ds1 cards). No extraction is needed. The
  impl-walkfix extract (river/stonewall/outobjects/bridge/warp) is
  byte-identical to the sweep's OUTDOORS copies (md5-checked); the
  build/assets/map set (floor/fence/objects/trees) is the TOWN set.
- **The authoritative tile list is the ds1's own file table.**
  `townN1.ds1` (v18) references exactly 8: `outdoors/treegroups`,
  `outdoors/stonewall`, `town/floor`, `barracks/warp`, `outdoors/river`,
  `town/objects`, `town/fence`, `outdoors/objects`. The proven walkscan
  load set (floor, fence, objects, trees, river, stonewall, outobjects,
  bridge, warp) matches it except: it loads `town/trees.dt1` (NOT
  referenced by townN1), loads `bridge.dt1` (not referenced by townN1;
  townE1 references it), and misses `outdoors/treegroups.dt1`.
- `Outdoor1.dt1` is an old-format (major 4) dt1 that `tools/mapview.py`
  cannot parse — and it is unreferenced by the town stamps, so it does not
  matter for this derivation.
- **The strip keys are not moor-floor files at all.** townN1's east band is
  border fill: x44–46 style 2 (tree palisade variants 2/8..2/23), x47–49
  style 2 seq 24, x50–51 style 3 (river), x52–56 style 5 seq 0 (void fill,
  all 25 subtiles bit0=1 — correctly unwalkable). In ANY provider pool
  (file-table-faithful included) those keys decode blocked; the hero walked
  (52.1,14.1) anyway. Conclusion: the strip floor words are not the walked
  ground — the composite owns it.

## Step 2 — the decode extension (build/impl-walkfix/moorwalk.py)

New lane script (standalone; walkscan.py untouched — astar_route/run15
imports keep their proven behavior):

1. Parse townN1 + townE1 (+ townEw variant, also fitting) + townEtrans from
   the impl-walkfix extract; load the proven 9-dt1 tileset.
2. Compose the level grid: townN1 at (0,0); townE1 at (ox,oy) overlaying
   every cell where its floor word is present (non-void, non-hidden, not
   (5,0) fill); townEtrans abutting at ox+57. Per-cell walkability from the
   PROVEN decode: percell/fy5fx subtile index, `prop % len(opts)` variant
   pick — unchanged machinery.
3. **Fit (ox,oy)** against the run-certified anchor cells (RUN3_SESSION
   run14b/run15 fits chain): MUST_WALK = notch (46,17), throat
   (45,17)(44,17)(43,17), corridor (38,17)(33,17)(28,17), arch snap
   (25.5,15.5), road-SE start (48.7,25.6), landing (52.1,14.1),
   (51,18)(52,16), mouth (48,18.5), park (50.7,8.3)(50.8,8.7), L1/L2 cells
   (72.1,7.4)(66.9,6.6)(58,13). MUST_BLOCK (forced closed — see step 3).
   Score lexicographic: exact anchor hits, then snap-passed, then
   |oy| then |ox−26|.
   **Result: ox=26, oy=0, unique** — the authored abutment (townN1 ground
   ends x43, townE1's g-band begins stamp x18; 44 = 18 + 26), zero vertical
   shift. Every anchor hits exactly except the arch decoration cell, which
   snap-passes (route12's own A* snapped the same goal). The (51,18)
   certified cell discriminates ox=25 (its stamp cell (26,18) is a 'c'
   decoration there) — 26 is the only clean fit.
4. **Forced closures** (floor-invisible, game-proven): the row-14/15
   jumble (49,14)(50,14)(49,15)(50,15) — R1's W-stall and R2's refused
   S-push; the (46,16) wall footing (the notch is a 1-row gap); the
   palisade band x44..49 × y6..15 — twelve waypoint-negative runs never
   crossed the fence anywhere except the notch thread.
5. A* (astar_route's proven 8-connected, no-corner-cut) + click projection
   `cursor = (400,278) + (16(dx−dy), 8(dx+dy))`, hold `11·cells + 5`
   (chebyshev cells; the run14-calibrated pad).

## Step 3 — the composed walkability (what the derivation claims)

- The approach strip x47..56 is **walkable townE1 ground** (style-0
  g-band, flag-000) for rows ~6..27, minus:
  - the 666-hut at level x52..54 rows 7..8 (style 6, decode-blocked),
  - the fence face footings ('w' cells) at level x48..49 rows 9..12 —
    exactly where the game refused the W-pushes, though the run only
    certified refusals at rows 14–15,
  - the forced closures above.
- The gate notch is a **1-row gap at row 17**: (46,16) footing closed,
  (46,17)–(47,17) open — matching the run14b/15 thread cursors. ((46,17)
  is fit-certified; everything E of it on row 17 is decode-only — the
  2026-10-14 re-examination below found no game evidence for the corridor
  cells (47,17)(48,17)(49,17), and frames are provably incapable of ever
  providing it.)
- townEtrans continues the deck ('=' rows 15..18) east at level x83..91 —
  consistent with w32's bridge crossing into Blood Moor (untested here;
  the w32 world-coord mapping was not re-derived).
- Known artifacts, recorded and route-irrelevant: the composed mask marks
  townE1's row-28 wall-footing band walkable at some columns (a (3,5,seq)
  variant resolves flag-0); object-level collision (fences, huts' hitboxes)
  is invisible to a floor decode and is covered by the forced closures +
  per-leg automap anchors.

## Step 4 — the A* routes (route16.json)

- **notch_to_arch** (the task's ask): (46,17) → (26,15), 20 steps:
  row 17 corridor (45,17)...(28,17) then (27,16),(26,15) — the same cells
  route12 derived and runs 12–15 proved; 21 cells with the start.
  Coarse legs: (46,17)→(41,17)→(36,17)→(31,17)→(26,15).
- **e2_to_arch** (the full derived approach): (52.1,14.1) → (26,15),
  27 steps: (52,14) (52,15) (51,16) (50,16) (49,16) (48,17) (47,17)
  (46,17) (45,17) (44,17) (43,17) .. (28,17) (27,16) (26,15). Every
  intermediate cell decodes walkable; the diagonal's (50,16)(49,16)(48,16)
  cells are uncertified-but-decoded (flagged for run16's anchors).

## Step 5 — the run16 script

`build/w82-run3/input-run16.txt` = input-run15.txt lines 1–141 verbatim
(the run9 prefix through MOOR-BASELINE-DONE) + the RUN16 extension:

```
# derived legs (cursor = (400,278)+(16(dx-dy), 8(dx+dy)); hold = 11*cells+5)
# M1 (52.1,14.1)->(48,17) 4.0c (288,270) h49   derived diagonal
# M2 (48,17)->(43,17)     5.0c (320,238) h60   notch thread, row 17
# M3 (43,17)->(38,17)     5.0c (320,238) h60   route12 corridor
# M4 (38,17)->(33,17)     5.0c (320,238) h60
# M5 (33,17)->(28,17)     5.0c (320,238) h60
# M6 (28,17)->(26,15)     2.0c (400,246) h27   arch base
# F1-F3 arch click spread unchanged (clicks 390 270 / 400 294 / 410 260)
# save-and-exit tail + w80 menu tail, run15-verbatim
```

Each leg automap-anchored (leg-1-diag .. leg-6-base, leg-arch). Grammar
click/ldown/bare-lu only; ~3914 presents; W82_GUEST_S=2400. M1/M2 are the
derived legs (run15's hand legs N1/N2/E1'/E2' reached the same corridor —
if run16's diagonal misbehaves, the anchors localize it to a cell).

## Verification

- `python3 build/impl-walkfix/moorwalk.py` — clean run, fit (26,0), both
  A* routes, artifacts `moor-walk/route16.json` + `moor-walk/mask-compose.png`.
- Composed-mask spot map (rows 4..30 × x20..70) eyeballed against every
  certified anchor and refusal; see Step 3.
- No runtime/tool/test edits; build/ is gitignored (the committed record is
  this file; RUN3_SESSION carries the run16 outcome entry per its own
  convention).

## NEXT

1. Boot run16 (W82_GUEST_S=2400, machine idle), fit leg-1..leg-6 anchors
   with the proven fit_lines machinery, run wp_check.
2. If M1's uncertified cells (50,16)(49,16) drag: fall back one row —
   run15's certified road-hug N1/N2 cursors reach the same notch row.
3. If the arch base is reached and wp_check is still IDENTICAL, the
   approach is closed and the remaining gap is the activation mechanic
   (F-spread) — a different lane.

## M1 DIAGONAL CERTIFICATION (2026-10-14, research sub-agent, branch
## t3/configure-recurring-scheduler-tick) — (50,16) CERTIFIED;
## (49,16)(48,16) UNVERIFIABLE

Task: certify or refute Step 4's three decoded-walkable-but-uncertified
diagonal cells (50,16)(49,16)(48,16) from existing frame evidence. No
runtime code was changed; all artifacts are under `build/w84-m1diag/`
(gitignored; fits.py, mask_check.py, overlay_map.py, fits.json,
fits-report.txt, m1diag-map.png + 21 per-frame overlay PNGs).

### The prescribed route is impossible (re-verified)

run16's per-leg "automap" frames were converted long since
(build/w82-run3/run16-png/, w81-moorpost/ppm2png.py) and re-inspected:
27-leg-1-diag through 33-leg-arch are PLAIN WORLD VIEWS — no dimming, no
blue trail (27 shows the hero fighting Quill rats on the open moor under
the Blood Moor label). The run17 re-anchor's TAB-loss finding stands;
there are no automap lines to chamfer-fit, and run16's world frames never
approach the strip anyway (the extension dropped L1..E2, M1 fired from
the prefix endpoint (72.1,7.4) into the Den mouth region, frames 28-33
trace the Den). run16 contributes nothing to the three cells.

### Method actually used

fitwin (the RUN18 locator; the fit_lines model) driven as a FULL-PLANE
multi-minimum search + lattice-alias profile + chain audit over 17 frames
from run13/14b/15/17/18. Machinery check: the search reproduces the
published park lock ((138,3) 1.48px -> (50.75,18.00), steer6705-150) and
the certified run14b chain start ((96,13) 2.15px -> (52.12,14.12),
32-ext-7-deepen) as strict globals. Structural finding: NEAR THE FENCE
every frame dual-locks at the (24,12)px lattice step — the stamp model
carries only townN1's walls, so over the strip the model's palisade lands
one lattice step off the frame's fence line and both locks score within
0.02-0.5px (the alias profile is flat to k=+-3: 1.5 vs 1.6px on the park
control). Absolute fits at the fence are therefore +-2-3-cell ambiguous
BY CONSTRUCTION; chain deltas plus the feet-anchor arithmetic arbitrate.
This generalizes the RUN18 corner A/B caveat to every fence-region fit in
the record, including three the record currently reads literally (below).

### Verdicts

- **(50,16) CERTIFIED — the game pathed the hero onto it.** Three
  independent settled anchors, each a footing-vs-strip dual whose
  footing-side reading puts the feet at/inside the game-proven notch
  footing pair (46,16)/(47,16) (raw-block decode; (46,16) forced-closed;
  the notch is a 1-row gap):
  1. run18 steer6705-75 (127-steer6705-75.ppm, 21:09:44Z): min0 (149,20)
     1.47px -> (47.94,16.56) [feet in (47,16)]; min1 (129,10) 1.49px ->
     (50.44,16.56) — INSIDE (50,16) — a 0.02px tie. Chain: 74->75->76 is
     coherent only under min1 (N-slide 3.0 with the W hold refused, then
     a S-slip 1.2; min0 requires a 2.75-cell W move on holds the record
     itself shows refused 76 legs straight, and an E gain on a W hold).
  2. run13 ext-4 (30-ext-4-map.ppm): min0 (151,19) 1.43px ->
     (47.94,16.81) [the (47,16) corner]; min1 (130,8) 1.51px ->
     (50.62,16.88) — INSIDE (50,16).
  3. run15 32-ext-7-deepen (its own frame, not the borrowed run14b fit):
     the same dual, (149,20) 1.48 vs (129,10) 1.53 -> (50.44,16.56) on
     the walk side. (The "twice-reproduced (52.1,14.1)" attribution for
     run15's E2 was an assumption from run14b — astar_run15.py's STARTS
     cites run14b's offset; run15's own frame at (96,13) fits 3.48px.)
  The three walk-side readings sit on ONE line — the gate-recess face:
  (50.69,15.81) -> (50.62,16.88) -> (50.44,16.56), continuing S to the
  certified park (50.75,18.0)+. Corroborating transit: run17's Q2
  refusal slide (50.7,14.4) -> (50.7,20.3) crossed row 16 at x~50.7
  between anchors. The composed mask's walk=1 for (50,16) MATCHES the
  game; it joins the MUST_WALK standard (owners' move to re-pin).
- **(49,16) UNVERIFIABLE.** No anchor ever placed feet inside; no chain
  crosses it (every row-16 anchor/transit is x>=50.44). Every adjacent
  approach was refused: from E, the steer6705-75->76 WNW hold issued
  from (50.44,16.56) gained zero W; from S, the mouth threads (run15
  E1' from (49.5,17.5), run17 Q2) were refused. The cell lies behind the
  object-level fence face at x~50.4-50.7 (rows 16-22) — the floor decode
  cannot see that fence, so walk=1 is untested, not contradicted.
- **(48,16) UNVERIFIABLE.** Same absence of evidence. The only in-band
  lock landing inside it (r17-33 min2 (148,17) 1.95px -> (48.38,16.88))
  is chain-rejected: it requires a 3.9-cell NW gain on Q1's SE leg
  (commanded (52.1,14.1)->(49,17)); the chain-coherent locks give Q1's
  recorded "<1 cell" WNW gain and leave the hero at (50.7,14.4). The
  closest recorded pose, steer-18's "(48.00,15.75)", is itself a rejected
  lock (next bullet) and lands in (48,15), not (48,16).

### Record corrections surfaced (recorded; owners' move)

- RUN18's "steer-18 measured (48.0,15.75) — the fence band N of the notch
  lip" is a fence-lattice dual-lock. Its frame's next-best walk lock
  ((121,12) 1.75px -> (50.69,15.81)) chains exactly to steer-19
  ((50.75,18.75), a pure S slide) and fits the steer-17->18 predicted
  camera shift; the published reading puts feet inside decode-blocked,
  palisade-forced (48,15). The deepest N reach E of the face is
  (50.69,15.81) — the road line, not the fence band.
- RUN17's printed absolutes for 32/33 ((48.4,14.4)/(47.9,14.6)) are one
  (24,12) lock off: the walk-side globals ((104,15) 1.86px ->
  (51.38,14.38), 0.01px better, decoded walk 0.7 cells from the certified
  run14b landing; published lands on decoded block) chain from the 30/31
  globals through E1/E2's commanded shifts. Their own +-2-cell caveat
  said as much.
- run13's post-L4 absolutes ((47.9,16.8) -> (47.5,22.2)) are the same
  -2.75x family; corrected, the refused thread reads (50.6,16.9) ->
  (50.3,22.2) — the same road-line slide run14b/17/18 show. Under its
  footing-side branch run13's L4 is also the ONE candidate transit of
  (49,16)/(48,16) (path (54.19,12.56)->(47.94,16.81) crosses both
  between anchors) — unresolvable from frames, so not certification.

### Impact on the routes

e2_to_arch's diagonal is certified at its (50,16) link; (49,16) is the
remaining unknown link — the open variant should not be attempted before
(49,16) is probed, and the one probe that would settle it is a closed-
loop pose-seeking leg N from the certified (50.44,16.56) pose. The avoid
route (run17's Q-chain, row 17) is unaffected and remains the safe
choice; nothing here changes the fence-refusal conclusion (runs 13/15/17/
18) — (50,16)'s certification STRENGTHENS it: the hero stood at
x=50.44-50.62 on row 16 and still could not move W.

## ROW-17 CORRIDOR + M1-DIAGONAL-REMAINDER RE-EXAMINATION (2026-10-14,
## research sub-agent, branch t3/configure-recurring-scheduler-tick) —
## NOTHING CERTIFIES, AND FRAMES NEVER WILL; THE MAP IS NOW EXPLICIT

Task: (49,16)(48,16) are UNVERIFIABLE (M1 section above) and the row-17
corridor beyond the notch — (47,17)(48,17)(49,17), the avoid route's
middle and e2_to_arch's (48,17)(47,17) — lacked certification. Re-examined
run16/17/18's automap frames for hero positions in those five cells.
Research only; artifacts under `build/w85-row17/` (gitignored; fits.py =
the w84 full-plane multi-minimum machinery + a target-cell watchlist,
spot.py = direct chamfer queries at would-be sibling offsets, zoom.py /
trail.py / cellzoom.py = hue-separated, lattice-composited strip crops,
fits.json, fits-report.txt, 19 overlay PNGs + composited crops).

### run16 contributes nothing (re-verified on fresh conversions)

The seven leg frames (27-leg-1-diag .. 33-leg-arch) re-converted from the
PPMs with w81-moorpost/ppm2png.py (single-source invocations — the run18
multi-file misuse incident) and inspected: NO automap in any of them (no
dimming, no blue trail — the recorded run16-only TAB anomaly), and the
world views trace the hero from the open-moor rat fight (27, "Blood Moor"
label) to the Den of Evil mouth (28, "To The Den of Evil") to INSIDE the
Den (32/33 carry the "Den of Evil" area label and the "Entering The Den of
Evil" banner). The strip was never approached; run16 cannot certify or
refute any of the five cells.

### New fits, and the two structures that decide everything

Full-plane fits over the frames w84 did not cover — run17 ext-1/2/3 (the
L-chain), ext-10/12 (Q3/Q5), ext-arch; run18 attach-2 steer-13/14/17/18/19
and attach-4 steer6705-01/77/78/79/113/115 — plus a scan of all 220
recorded run18 log poses for x 47-51 × y 15-19. Every in-cell lock found
reduces to one of two artifacts:

1. **THE FENCE-LATTICE FAMILY IS DEGENERATE.** On the very frames that
   certify (50,16), the sibling offsets one (8,4) step apart — each
   placing the hero one cell further W along the fence — score within
   0.11-0.17px of the certified lock: steer6705-75 (129,10) 1.49px ->
   (50.44,16.56) certified, but (137,14) 1.58px -> (49.44,16.56) INSIDE
   (49,16) and (145,18) 1.50px -> (48.44,16.56) INSIDE (48,16); run13
   ext-4 likewise (1.51 / 1.63 / 1.53px). The stamp model carries only
   townN1's walls; slid ALONG the drawn fence line the palisade re-aligns
   line-to-line at every lattice step. Consequence: **no chamfer fit,
   current or future, can certify or refute (49,16)/(48,16) or the
   row-17 corridor cells** — steer6705-76's own frame scores its
   (49,17)/(48,17) siblings 1.66/1.58px against the chain lock's 1.53px.
   The arbiter is the hold-response offset-delta chain, and it is exact
   at k=0 only: 74->75->76 = (-22,+13)px then (+6,-5)px, i.e. a 3.0-cell
   N-slide then a 1.0-cell S-slip ((50.69,19.56) -> (50.44,16.56) ->
   (50.69,17.56)); the k=+1 sibling forces a (+1.25,+1.0) E gain on
   leg-76's WNW hold and k=+2 a (+2.25,+1.0) E gain — both incoherent.
2. **THE PHANTOM FAMILY.** Every other in-cell lock is a member of a
   screen-stable artifact family at offset ~(147-151, 10-18): r17-34-q2
   min2 (151,18) -> (48.06,16.94); r17-35-q3 min2 (151,18) identical;
   r17-37-q5 min3 (151,16) -> (48.31,17.19); r17-39 min2 (147,17) ->
   (48.44,16.81); r18-s19 min3 (151,15) -> (48.44,17.31); r18-6705-77
   min5 (151,17) -> (48.19,17.06); r18-6705-78/79/113 all (151,10) ->
   (49.06,17.94) — the SAME offset across frames whose chain-true offsets
   differ by up to 45px ((151,-8) vs (150,-53)). A camera-relative pose
   lock cannot hold a fixed screen offset while the camera moves 45px;
   each member is 0.9-1.5px worse than its frame's chain-coherent lock;
   and each breaks the exact neighbour chain (accepting r17-33's min2
   (48.38,16.88) breaks the 33->34 delta (+40,-25)px, which lands
   (50.69,14.56)+(0.63,+5.63) = (51.31,20.19) EXACTLY on r17-34's global —
   the recorded refusal slide; under min2 the same delta reads (+2.94,
   +3.31), an E gain on Q2's pure-W hold). This supersedes the M1
   section's approximate "3.9-cell NW gain" phrasing for that lock — same
   verdict, exact argument.

Supporting scans: the 220-leg log contains NO anchor pose inside any of
the five cells (the only row-16 hits are the two rejected footing-branch
duals steer-18 (48.0,15.75) and steer6705-75 (47.94,16.56), plus leg-212's
(47.25,18.0) flicker — a (+28,+14)px ~one-lattice-step sibling of the
frozen park lock, jitter per the run18 record). run17's Q3/Q5/ext-arch
frames re-fit to the same fence-SE-corner park ((51.2-51.3, 20.1-20.2),
identical offsets (151,-8)±1 — zero movement, the stall confirmed). Hue-separated
strip renders (q2, steer6705-76, park-115) show the blue walked-path trail
hugging the feet anchors E of the face with NO trail pixel W of x~50.4 on
rows 15-18; the target-cell diamonds are dark in all three. Outside my
frame set, r15-31-thread's min1 (141,11) 2.26px -> (49.56,17.19) INSIDE
(49,17) — the one in-cell lock in the wider record — is the (+20,+10)px ≈
(24,12) lattice sibling of its own global (52.06,17.19) 1.99px: alias,
not occupancy.

### Verdicts

- **(50,17) CERTIFIED (new).** steer6705-76's chain-pinned settled pose
  (50.69,17.56) is INSIDE (50,17) — same standard as (50,16): the 75->76
  offset delta pins it exactly, leg-76's zero-W response is coherent, and
  the road-line transits (steer-18/19's (50.69,15.81)->(50.75,18.75)
  S-slide; run17's Q2 refusal slide (50.69,14.56)->(51.31,20.19)) cross
  it. With (50,16) and the park (50.75,18.0), the gate-recess road line
  is now certified on rows 16-18; the slide transits also cross row 15
  at x~50.7 (the forced-closed jumble column — see below).
- **(49,16), (48,16) — UNTESTED** (sharpened from UNVERIFIABLE): frame
  fits are provably incapable of deciding them (degeneracy 1); no chain
  crosses them (every row-16 anchor/transit pinned at x>=50.44); the one
  candidate in-cell lock (r17-33 min2) is refuted by the exact 33->34
  delta. The decode's walk=1 stands untested — neither certified nor
  refuted.
- **(47,17), (48,17), (49,17) — UNTESTED.** The row-17 corridor beyond
  the notch has ZERO direct game evidence. Every hold aimed at the
  row-17 line was refused BEFORE reaching it (run17 Q2 issued from
  (50.7,14.4) — S-slid at the face x~50.7, ~3 cells E of (47,17); run18's
  76 park legs aimed (48,17.3/18/18.7) — zero movement at x~50.7); the
  in-cell candidate locks are phantom-family or degenerate siblings; the
  trails show no crossing. The refusal record does NOT contra-indicate
  these cells — it never reached them — and the decode's walk=1 stands
  untested.

### The walkable map after this pass (disputed region only)

| cell | composed decode | best game evidence | status |
|------|-----------------|--------------------|--------|
| (52,16) | walk | run14b/15 chain fit (52.12,14.12) | CERTIFIED |
| (51,17) | walk | none | UNTESTED |
| (50,17) | walk | steer6705-76 chain anchor + slide transits | CERTIFIED |
| (49,17) | walk | r15-31 min1 = lattice alias; phantom (49.06,17.94) | UNTESTED |
| (48,17) | walk | phantom (48.31,17.19)/(48.44,17.31) refuted | UNTESTED |
| (47,17) | walk | none at all | UNTESTED |
| (46,17) | walk | MUST_WALK notch anchor (the fit hits exactly) | CERTIFIED |
| (50,16) | walk | three independent chain anchors | CERTIFIED |
| (49,16) | walk | none; frames degenerate | UNTESTED |
| (48,16) | walk | r17-33 min2 refuted by the 33->34 delta | UNTESTED |
| (47,16) | block (raw) | footing branch of the duals (rejected) | decode-block |

### Impact, and the one probe that settles it

Route geometry is unchanged (the decode stands validated where tested);
what changes is the map's honesty — the row-17 corridor E of the notch and
the diagonal remainder are DECODE-ONLY, so any route through them
(e2_to_arch's diagonal tail, the avoid route's middle) is an untested
gamble, and the open variant should still not be attempted before the
cells are probed. Frames are permanently incapable of settling them
(degeneracy 1), so the probe is the GAME_CONTROL_API closed-loop walker:
walk_to targets in absolute subtiles (absolute = stamp*5 + (5346,4671),
arrival verified ±3 subtiles by the unit accessors, no frames, no fits) —
(49,16)=(5591,4751), (48,16)=(5586,4751), (47,17)=(5581,4756),
(48,17)=(5586,4756), (49,17)=(5591,4756). One short boot certifies or
refutes all five cells. Runtime work — the owners' lane; recorded here as
the named next. (Until then the practical entry route remains the solved
interior-target hold: the game's own pathfinder crosses the gate without
any of these cells needing to be walked.)
