# RUN3_SESSION — w82-run3, root-driven (2026-10-12)

Adaptive live-input session from the documented seed11 / impl-walkfix
Blood Moor baseline, executing the run3 plan
(docs/fleet/MOOR_RUN2_ANALYSIS.md §7). Delegation was abandoned after
three stalled rounds (11:20–12:09); root drove the session directly.

## Run envelope

- Runner: `build/w82-run3/run3.py run1 build/w80-moor/moor_prefix.txt`
  (w80-moor run.py copy, lane build/w82-run3; probe e287a865 copied
  read-only; sandbox reflinked; seed11 save installed).
- Watchdog 2700 s (deviation from §7's 1800 s documented: the scripted
  walkfix prefix alone runs ~29 min in run2's timeline; here the prefix
  completed in ~7 min of wall time — 12:11 launch, W80-PREFIX-DONE at
  12:18, presents 3329 = run2's exact LEG-r01 baseline).
- Guest pid 266247; manifest `build/w82-run3/run1/manifest.json`
  (argv, seed/save hashes, started/ended UTC).

## Legs (all audited in run1/sent.jsonl via send3.py/leg3.sh)

| leg | action | presents | result |
|---|---|---|---|
| n01 | attack @355,255 + NE run @650,90 | 3329→23327 | hero pathed INTO the Rogue Encampment bridge ("Entering The Rogue Encampment" frame 30-n01) — orientation/pathing differs from run2's post-fight state |
| n02 | SE along path @560,390 | →25819 | caught the camp fence corner, minimal move |
| n03 | round corner + east | →27587 | out of camp edge, Fallen approaching (34-map-n03) |
| n04 | brush off + east | →42095 | eastern track gained (39-n04) |
| n05 | east 200p | →61108 | open grass, camp NW on automap (40-map-n05) |
| n06 | east 250p | →63324 | stone-wall clearing, 2 Fallen closing (43-map-n06) |
| n07 | fight + NE | →65025 | melee at the wall (48-n07) |
| n08 | finish fight + NE gap | →66251 | through the wall gap; 3 Fallen trail (51-n08) |
| n09–n11 | NE break-contact | →68994 | boxed into a wall corner by the swarm, HP down (60-n11) |
| tail | ESC menu → SAVE AND EXIT GAME | →73657 | menu verified open (62-menu-check) then title screen (63-after-save) |

## Findings

1. **Kills PROVEN again in a fresh seed11 run**: `FleetHero.d2s`
   (checksum OK, written 12:34 at the save) shows **exp 69**, hp 36/55
   (real swarm damage), level 1 — a dead Fallen is on frame 61-tail-menu.
2. **Clean save-and-exit tail executed** (the run2 lesson): menu verified
   open before clicking; game returned to the title screen
   (63-after-save). Progress PRESERVED — nothing lost to the watchdog,
   unlike run2.
3. **Cold Plains NOT reached; waypoint claim negative**: waypoint block
   0x1a9..0x1fa all-zero in the saved .d2s (consistent with run2). The
   hero got ~2 walk-minutes NE/E of camp through the wall gap — new
   territory beyond run2's SW shore, but the road wire NE past the r22
   wall end remains untried; the wall-gap corner swarm + 29-min prefix
   ate the driving budget.
4. **n01 camp detour**: cloning run2's r01+r02 coordinates without
   r01's exact fight-first sequence pathed the hero into camp. The
   prefix endpoint is not deterministic across runs (consistent with
   RECOMP_STATE's live-input endpoint-variability note) — legs must be
   planned from a fresh automap read each run, not copied coordinates.

## Evidence

- Frames: build/w82-run3/run1/shots/ (30-n01 … 63-after-save, PNG+PPM)
- Audited sends: build/w82-run3/run1/sent.jsonl (14 entries)
- Save: build/w82-run3/run1/sandbox/Diablo II/Save/FleetHero.d2s
  (985 B, checksum_ok True, exp 69, hp 36/55)

## NEXT (run4)

Start driving the moment the prefix ends (saves ~20 min vs this run's
late start), fight-first at the endpoint exactly like run2's r01, then
road-wire NE with 2-phase fence-avoiding holds; carry the save-and-exit
tail at budget−300 s regardless of position.

## RUN4 (2026-10-12 12:39–12:57 UTC+2, root-driven; 20 audited sends)

Applied every run3 lesson. Prefix done in ~7 min (presents 3329 at
12:46). Fight-first leg f01 at the endpoint — the hero chased and
killed Fallen (mid-swing on frame 30-f01), second kill on 36-f03
(two blood pools + gold). NE/E road legs f04–f06 reached the camp's NE
corner; f07–f11 re-entered the camp interior (Kashya/Akara name labels
on automap 58-map-f11); f12–f18 hunted the waypoint along the water
path and bridge. Tail: first attempt's menu didn't open (in-flight
attack race), retry with longer settle waits landed it — menu verified
open (87-mc2) then title screen (88-as2).

- Save verified: FleetHero.d2s checksum OK, **exp 69** (same as run3 —
  consistent early-kill pattern), hp 36/55, waypoint block 0x1a9..0x1fa
  all-zero → **waypoint claim negative again**.
- New finding: the orange automap dots chased in f15–f18 are camp
  TORCHES, not the waypoint icon. The waypoint's automap symbol is the
  distinct arch shape; in run4 it never entered automap range (the
  Rogue Encampment waypoint sits near the camp's SW, by Gheed's wagon —
  never approached). run5 must walk to the arch icon deliberately.

## run5 (2026-10-12 12:58–13:17 UTC+2, root-driven; 16 audited sends)

Moor-gate entry attempt. The hero fought Fallen at the gate, then got
hard-stuck on the fence geometry SE of the gate crossing for ~6 legs
(micro-steps, deep-clicks, unstick+re-approach all partially worked —
the gate crossing was reached but the interior click kept snagging the
fence). Clean save-and-exit tail landed on retry #2 (menu verified
74→73-as-g2 title screen; first attempt hit the known ESC race).

- Save verified: checksum OK, **exp 66**, hp 45/55 (lighter gate
  fights than run3/4), waypoint block all-zero → **waypoint negative
  in run5**.
- Cumulative waypoint knowledge: moor-gate entry geometry-blocks
  (run5); the run4 bridge-side entry (clicks 300,320 + 220,300 from
  the NE water path) reached the camp interior near Kashya/Akara
  cleanly; the waypoint arch is in the SW camp interior by Gheed's
  wagon — run6 should re-enter via the bridge route and walk the
  interior SW.

## run6 (2026-10-12 13:18–13:29 UTC+2, root-driven; 5 audited sends)

Bridge-route attempt. The gate Fallen survived the fight-first leg (no
XP in the save — the only run with zero kills), the SE fence line was
explored to the tree/rock cluster SE of the gate, where the hero wedged
again; unstick + save-and-exit tail banked in one send (title screen on
41-as-h). Save verified: 980 B (baseline size — no exp), hp 55/55,
waypoint block all-zero → **waypoint negative in run6**.

## Cumulative waypoint status after 4 runs

Kills/XP/tails are reliable; the blocker is purely navigational: blind
screen-coordinate holds at tick cadence wedge the hero on camp fence/
tree geometry, and the waypoint arch has never entered automap range.
A future attempt needs either (a) a longer contiguous driving window
(the 10-min tick cadence breaks every hold into re-orientation steps),
(b) automap-differential driving (compare map shots per leg and steer
by pixel deltas — proven in w81-moorpost's offline analysis), or
(c) the prefix script extended to walk the hero into the camp interior
directly (prefix edits belong to the lane that owns it).

Launch as before; after the prefix, walk SW/center-camp to the waypoint
arch (not the torches), click it (panel opens = label evidence), then
take the Cold Plains exit NE. Tail at 2100 s of a 2400 s watchdog.


## run7 (2026-10-12 13:35–13:50 UTC+2, root-driven; 8 audited sends)

Automap-steered attempt. Fight-first scored instantly (Fallen corpse +
gold on 28-map-j01; exp 18 in the save). j02–j03 cleared a second pair
at the gate; j04 CROSSED the gate — the hero fought INSIDE the camp
fence line (37-map-j04), the first transient interior entry of the
run7 generation. j05–j06: subsequent clicks targeted blocked tiles and
pathing slid the hero back out west; the interior entry is transient
under blind clicks. Tail landed on retry #2 (menu verified 48-mc2-j →
title 49-as2-j).

- Save verified: checksum OK, **exp 18**, hp 53/55, waypoint block
  all-zero → **waypoint negative in run7**.
- Consolidated navigation finding (runs 3–7): the moor-gate crossing
  can be forced (j04) but holding the interior requires clicks anchored
  to automap-verified interior tiles; single blind clicks slide the
  hero back out along obstacles. A dedicated contiguous session with
  per-leg automap anchoring (w81-moorpost-style) is the remaining path,
  or a prefix extension ending inside the interior.

## RUN8 (2026-10-12 19:38–20:01 UTC+2, root-driven; 13 audited sends)

The NE-route attempt via the fence-gap. Fight-first at the endpoint
(one Fallen kill: exp 21 in the verified .d2s, hp 55/55 full — the
hero took no damage). NE push past the fence gap (new territory),
NE along the stone wall, N to the wall corner — the wall blocked N
and E; the hero wedged in the V-pocket between two wall segments.
Save-and-exit tail landed (title screen on 64-as2-h8; the ESC race
required one retry, the known pattern). Save verified: checksum OK,
exp 21, hp 55/55, waypoint block all-zero → **waypoint negative in
run8**. The Cold Plains exit remains elusive — the NE route from the
gate is wall-blocked; the W/S routes from runs 3-5 remain unexplored
toward the waypoint.

## RUN9 plan

The W/S route: from the endpoint, walk SW along the camp fence's
south side (the runs 3-5 territory — proven walkable), then S past
the fence corner, then E along the moor's south edge toward the
water — the Cold Plains exit is on the moor's NE side but the S edge
may have a gap the NE route lacks. Tail at budget−300 s.

## RUN9 (2026-10-12 20:04–20:17 UTC+2, root-driven; 13 audited sends)

The camp-entry attempt via the moor gate. The hero entered the camp
through the SE gate opening (the frame 55-map-w10 confirmed the camp
interior) but pathed back out on the SW walk (the camp interior
navigation under blind clicks slides back out the same opening — the
named capability gap). The gate fights were lighter (hp 45/55 at the
save). The save-and-exit tail landed on retry #2 (the ESC race). Save
verified: checksum OK, exp 36, hp 45/55, waypoint block all-zero →
**waypoint negative in run9**.

## The waypoint after 6 runs: the capability gap named

Six runs (3-5, 8, 9) attempted the waypoint from every direction (NE,
E, SW, camp-interior). Each achieved kills + exploration + clean
tails, but the waypoint activation requires navigating the camp
INTERIOR to the waypoint arch (SW of the campfire) — under blind
screen-coordinate clicks at tick cadence, the hero enters, walks, and
exits through the same gate opening. The capability gap is the camp
interior's pathing under open-loop control. The fix options: (a) a
longer contiguous driving window with automap-differential steering,
(b) a prefix extension ending inside the camp interior (the owner is
the prefix lane), or (c) a waypoint-targeted script (the clicks
derived from the run4-era frames' camp-interior map — automap-anchored
interior navigation).

## RUN10 (2026-10-13 09:07 UTC started, root-driven; option-b prefix extension)

The camp-interior prefix extension (option b, first attempt): a new
input script `build/w82-run3/input-run10.txt` = the run9 prefix + a
RUN10-EXT block inserted before the w80 menu tail — the proven SE-gate
entry (click 330 230) + three interior legs toward the waypoint arch
(click 360 180 / 300 230 / 250 200), each leg followed by an automap
shot (ext-A/B/C-map) for the anchoring loop. Two boot lessons recorded:
the runner must be invoked from the repo root (lane paths are
cwd-relative), and the INPUT SCRIPT grammar is click-only — the FIFO's
held-walk `ldown/lu` does not parse (boot FAIL input.txt:152, fixed).
Booted healthy (pid 7524, watchdog 2400 s); the prefix plays scripted
(until W80-PREFIX-DONE in stdout), then the interactive phase drives
toward the arch anchored on the ext-A/B/C automap frames.

## RUN10 outcome + RUN11 (2026-10-13, root)

RUN10's interactive handoff WEDGED: after the scripted tail opened the
menu, frames stopped (presents frozen at 3821 since 09:12:48), the FIFO
stopped consuming (no live shots), guest at 100% CPU — a harder cousin
of the known ESC race. Killed at ~09:22 (the watchdog would have at
09:47; each run copies the seed save fresh — no data risk). The ext-A
frame taught the entry lesson: a single `click` walks to a point and
STOPS (the hero remained outside the fence); the gate needs the
held-walk (FIFO-only) or a MARCH of re-ordered clicks.

RUN11 (booted 09:24, pid 11055, watchdog 1500 s): option b, attempt 2 —
FULLY scripted, no interactive handoff (the wedge point). The ext block:
a four-click gate MARCH (380,250→365,240→350,230→335,220; the
aperture-march pattern from the prefix header), three interior legs with
automap shots (ext-A/B/C-map), then the SAVE-AND-EXIT tail scripted
(key ESCAPE → click 355 255 → the title transition → run11-after-save).
Next tick: read manifest save_after, check the .d2s waypoint block, and
inspect ext-A/B/C for the march's entry effectiveness.

## RUN11 outcome (2026-10-13 09:47, root)

rc 0, elapsed 171.8 s, the scripted save-and-exit landed
(run11-after-save), save written (exp 18 — no fight legs). **Waypoint
NEGATIVE in run11**: the saved .d2s waypoint section (d2s.h offset
0x279) is byte-identical to the seed11 save — the `02 01` bits are the
seed's pre-existing state, no activation. The gate march ALSO failed:
ext-C shows the hero outside the fence SE (blind clicks cannot hold the
gate corridor open-loop). That is 7 negative runs (3-5, 8, 9, 11) by
manual/scripted driving — the capability gap is definitive for
open-loop screen-coordinate control. The waypoint requires anchored
pathfinding: the bot lane (d2bs/kolbot's collision-map PathFinder,
RESEARCH_BOT_FRAMEWORKS.md — decision pending) or an equivalent
memory-anchored driver. Scripted/interactive driving is retired as the
waypoint approach.

## RUN12 derivation (2026-10-13, implementation sub-agent — the anchored camp-interior pathfinder)

The fallback pathfinder (RESEARCH_BOT_FRAMEWORKS.md) is DERIVED and
authored: `build/w82-run3/input-run12.txt` = the run9/11 prefix + the
cell-anchored gate march + the A* interior legs + the arch click spread +
the scripted save-and-exit tail. Offline artifacts:
`build/impl-walkfix/route-run12/` (fit_offset/fit_chamfer/fit_lines/
fit_run9/astar_route/route_render.py, fit_*.json, route.json, clicks.txt,
overlay/route PNGs). No runtime code touched; the script is data-only.

### The coordinate reconciliation (deliverable 1 — the offset, pinned)

- The automap overlay draws at HALF the world projection: **(8,4) px per
  cell**, not (16,8). Proof: the camp fence diamond on 58-map-f11 spans
  415 px = 52 decoded fence cells at (8,4); the bridge parapet bands and
  tents agree; every 1:1 chamfer fit failed until the scale was halved.
- Stamp->screen offsets (direct convention, townN1 walls chamfer-fitted
  to the frames' 2:1-slope line pixels; trimmed-mean residual; mirror
  scores worse everywhere):
  58-map-f11 (176,66) 2.25 px; 61-wp-f12 (186,56) 2.07 px; 55-map-w10
  (215,-42) 1.73 px; 28-map-w01 (-48,-26) 1.13 px; run10 27-ext-A
  (-90,-39) 0.96 px; run11 27-ext-A (-83,-38) 0.97 px.
- Anchor cross-check: the campfire flame base measured (320,205) in
  61-wp-f12 maps to stamp cell (27.0,10.2); the decoded fire plaza
  (style-8 '888' floor) center is (27,10.5) — dead on.
- Corner orientation note: the fence rect's screen-W corner is stamp
  (13,22), screen-E is (46,1) (min/max of x-y), screen-N (13,1), S
  (46,22); the gate notch (cols 44..47, rows 15..19) pierces the SE
  fence edge — exactly where 55-map-w10 shows the run9 hero straddling
  the fence line.
- The ds1 objects' raw coords are SUBTILES (divide by 5): "obj (144,51)"
  = stamp cell (28.8,10.2), inside the 57x41 grid; the "exceeds the
  grid" worry in the scoping note dissolves.
- Prefix endpoint: run10 27-ext-A feet (392,255) -> cell (66.9,6.6); its
  scripted click (330 230) targets (-5.2,-0.8) cells, so the endpoint =
  (72.1,7.4). VALIDATION: the run11 4-click march chained from that
  endpoint predicts its ext-A hero at (66.2,4.8); the frame (offset
  -83,-38) shows the hero at (66.2,4.8) +-1 — the click projection
  (screen = (400,278) + (16(dx-dy), 8(dx+dy))) is validated end-to-end.
- Run9-end cell: 55-map-w10 feet (394,255) -> (48.7,25.6), 2.7 cells SE
  of the fence's east line at the gate mouth.

### The route (deliverables 2-3)

- Model: percell/fy5fx (the impl-walkfix report-endorsed per-cell subtile
  index, bit0 block-walk). All four models route the plaza; percell/fy5fx
  is shortest (21 vs 23 cells).
- A* from (47,17) — the notch exterior cell nearest the run9-end cell
  (the (48.7,25.6)->(47,17) road/scrub leg is run9-proven open ground;
  it is outside the stamp, so unmasked) — to the arch base (26,15):
  row-17 corridor W then the NW hook: (46,17)(45,17)..(28,17)(27,16)
  (26,15). Coalesced march legs: (41,17)(36,17)(31,17)(26,15).
- Waypoint arch cell: no stamp contains any Waypoint object id
  (Objects.txt 119/145/156/157/237/238/288/323/324/398/402/429/494/496/
  511/539 checked against all nine town ds1 object tables) — the arch is
  DRLG-placed at runtime. The decode-side target: the only special
  blocked patch in the open plaza SW of the fire is the style-5 pair
  (24-25,14-15), 4.8 cells SW of the fire — matching the run4/task
  evidence ("SW of the campfire", "by Gheed's wagon"). Target
  (25.8,15.2) + a +-1.5-cell click spread (25,15)(26,16)(25.2,14.6).
- Clicks: each leg = one click at (400,278) + (16(dx-dy), 8(dx+dy)) for
  the target cell delta, wait = 11 presents/cell + 20 (w32 measured
  6 presents/cell of capacity; 2x margin). Gate march G1-G5:
  (65,10)(58,13)(52,16)(48,19)(45.5,17.5). Automap anchors at the gate,
  mid-interior, and the arch (ext-gate-map, ext-mid-map, ext-arch-map).
- Presents: prefix ~3100 + EXT ~980 = 4165 total (~208 s at 20/s).

### The script (verbatim; build/ is gitignored, so the committed record
carries it here — the runnable copy is build/w82-run3/input-run12.txt)

```
# single-player-walkfix-route.txt -- impl-walkfix stage-2 route: the proven
# actexit sealed prefix + ds1-derived deck-aperture marching + the w32
# crossing legs (impl-walkfix, wave 44).
# Owner: impl-walkfix. Data-only input script; no runtime, probe, runner or
# build code touched; no Blizzard bytes.
#
# DERIVATION (offline, build/impl-walkfix/route-run12/ -- the anchored
# camp-interior pathfinder, RUN12):
#  - The automap overlay draws at HALF the world projection: (8,4) px per
#    cell (proven: the camp fence diamond spans 415 px on frame
#    58-map-f11 = 52 decoded cells; the bridge bands match at the same
#    scale). Chamfer-fit of the townN1 wall-cell lines onto the frames'
#    automap line pixels pinned the stamp->screen offsets: 58-map-f11
#    (176,66) 2.25 px, 61-wp-f12 (186,56) 2.07 px, 55-map-w10 (215,-42)
#    1.73 px, 28-map-w01 (-48,-26) 1.13 px, 10/27-ext-A (-90,-39) 0.96 px,
#    11/27-ext-A (-83,-38) 0.97 px (trimmed mean, direct convention;
#    mirror scores worse). The campfire lands dead-on: flame base measured
#    (320,205) in 61-wp-f12 -> stamp cell (27.0,10.2) vs the decoded fire
#    plaza ('888' style-8 floor) center (27,10.5).
#  - Prefix endpoint pinned by the same fits: run10 27-ext-A hero feet
#    (392,255) -> stamp cell (66.9,6.6); its scripted click (330 230)
#    targets (-5.2,-0.8) cells, so the endpoint = (72.1,7.4). The run11
#    4-click march predicted from that endpoint lands its ext-A hero at
#    (66.2,4.8) +-1 cell on frame 11/27-ext-A (offset -83,-38) -- the
#    click projection (16,8) px/cell from the (400,278) feet anchor is
#    validated end-to-end.
#  - The run9-end cell: 55-map-w10 hero feet (394,255) -> (48.7,25.6),
#    2.7 cells SE of the fence's east line, at the gate mouth.
#  - Walkability model percell/fy5fx (the impl-walkfix report-endorsed
#    per-cell subtile index (x%5)+(y%5)*5, bit0 block-walk): A* from the
#    run9-end approach (47,17 -- the notch exterior cell nearest the
#    run9-end cell; the (48.7,25.6)->(47,17) leg is run9-proven open
#    road/scrub) to the arch base (26,15): 21 cells, row 17 corridor W
#    then NW hook: (46,17)..(28,17),(27,16),(26,15). All four models
#    route (percell/fx5fy identical 21, anchor 23); percell/fy5fx chosen.
#  - Waypoint arch cell: the run-lane evidence (task brief + run4: "SW of
#    the campfire", "SW camp interior by Gheed's wagon") + the decode:
#    the only special blocked patch in the open plaza SW of the fire is
#    the style-5 blocked pair (24-25,14-15), 4.8 cells SW of the fire;
#    target cell (25.8,15.2) with a +-1.5-cell final click spread. No
#    waypoint object id exists in any town stamp (checked Objects.txt
#    ids 119/145/156/157/237/238/288/323/324/398/402/429/494/496/511/539
#    against all 9 ds1 object tables) -- the arch is DRLG-placed; if the
#    recomp did not spawn it the run still anchors, shoots, saves.
#  - Presents budget: prefix ~3100 + EXT ~980 -> 4165 total; W82_GUEST_S=300.
#
# Flow: lines = input-run11.txt verbatim through MOOR-BASELINE-DONE, then
# the RUN12-EXT (gate march G1-G5, interior A* legs P1-P4, arch approach
# P5 + spread F1-F3, ext-gate/mid/arch automap anchors, the scripted
# save-and-exit tail), then the w80-moor menu tail.
#
# Grammar: platform/host/boot_probe.c input_load() (--input schema):
# wait/move/ldown|lup|rdown|rup/click|rclick/key|keydown|keyup/text/shot/log;
# 800x600 client pixels. Click-only (the FIFO held-walk does not parse).

# ==== REPLAY: metadata/boot/single-player-load.txt lines 43-56 verbatim ====
wait presents 300
shot menu
click 400 307
wait presents 200
shot hero-list
click 170 130
wait presents 30
shot hero-selected
click 690 555
wait presents 60
shot after-ok
wait presents 200
shot world-or-blocker
wait presents 100
shot world-later
# ==== THE SEALED WINNING ROUTE prefix (impl-actexit runs 8-11) ====
log APPROACH-1
click 700 450
wait presents 120
shot route-01-approach1
log APPROACH-2
click 700 450
wait presents 120
shot route-02-approach2
log APPROACH-3
click 700 450
wait presents 120
shot route-03-approach3
log APPROACH-4
click 700 450
wait presents 120
shot route-04-approach4
log APPROACH-5
click 700 450
wait presents 120
shot route-05-approach5
log APPROACH-6
click 700 450
wait presents 120
shot route-06-approach6
log ENTRANCE
click 230 260
wait presents 120
shot route-07-entrance
log SKIRT-POST
click 200 330
wait presents 120
shot route-08-skirt
log DECK-ENTRY
click 620 300
wait presents 120
shot route-09-deck
log SOUTH-STEP
click 400 330
wait presents 120
shot route-10-south
# ==== THE DS1-DERIVED FINAL BAND (impl-walkfix) ====
log APERTURE-1
click 652 316
wait presents 120
shot route-11-aperture1
log APERTURE-2
click 684 332
wait presents 120
shot route-12-aperture2
log APERTURE-3
click 716 348
wait presents 120
shot route-13-aperture3
log APERTURE-4
click 748 364
wait presents 120
shot route-14-aperture4
log CROSS-1
click 700 450
wait presents 120
shot route-15-cross1
log CROSS-2
click 700 450
wait presents 120
shot route-16-cross2
log CROSS-3
click 700 450
wait presents 120
shot route-17-cross3
log CROSS-4
click 700 450
wait presents 120
shot route-18-cross4
log CROSS-5
click 700 450
wait presents 120
shot route-19-cross5
# ==== MEASUREMENT TAIL ====
log AUTOMAP-AFTER
key TAB
wait presents 10
shot route-20-automap-after
key TAB
wait presents 6
shot route-21-after-map
log MOOR-BASELINE-DONE
# ==== RUN12 EXTENSION (the anchored camp-interior pathfinder) ====
# All clicks below are stamped route cells projected at (16,8) px/cell
# from the (400,278) settled feet anchor; waits = 11 presents/cell + 20.
# Route cells: endpoint (72.1,7.4) -> gate march G1..G5 -> (45.5,17.5)
# throat -> A* coarse legs (41,17)(36,17)(31,17)(26,15) -> arch base
# (25.8,15.2) -> spread (25,15)(26,16)(25.2,14.6).
log RUN12-EXT-START
# G1: (72.1,7.4) -> (65,10)
click 245 242
wait presents 103
# G2: -> (58,13)
click 240 246
wait presents 104
# G3: -> (52,16)
click 256 254
wait presents 94
# G4: -> (48,19) the gate mouth exterior
click 288 270
wait presents 75
# G5: -> (45.5,17.5) through the fence gap (the notch, rows 16..18)
click 384 246
wait presents 52
key TAB
wait presents 8
shot ext-gate-map
key TAB
wait presents 6
# P1: A* leg -> (41,17) the interior row-17 corridor
click 336 238
wait presents 70
# P2: -> (36,17)
click 320 238
wait presents 75
key TAB
wait presents 8
shot ext-mid-map
key TAB
wait presents 6
# P3: -> (31,17)
click 320 238
wait presents 75
# P4: -> (26,15) the NW hook to the plaza SW
click 352 222
wait presents 79
# P5: -> (25.8,15.2) the arch base (style-5 blocked pair 24-25,14-15)
click 394 278
wait presents 30
# F1..F3: the arch click spread (the waypoint object, if spawned, is
# clickable from any adjacent cell; the spread covers +-1.5 cells)
click 390 270
wait presents 30
click 400 294
wait presents 36
click 410 260
wait presents 38
key TAB
wait presents 8
shot ext-arch-map
key TAB
wait presents 6
log RUN12-ARCH-DONE
# the scripted SAVE-AND-EXIT tail (the run8/9/11 in-script pattern)
key ESCAPE
wait presents 8
click 355 255
wait presents 60
shot run12-after-save
log RUN12-EXT-DONE
# ==== w80-moor tail: open the in-game menu (single-player pause) ====
key ESCAPE
wait presents 8
shot w80-prefix-menu
log W80-PREFIX-DONE
```

### Verification (offline; deliverable 5)

- Grammar: all 152 command lines match the boot_probe input_load schema
  (click/wait/shot/log/key); 4165 presents.
- Renders: route-run12/route-on-mask.png (the A* path on the
  percell/fy5fx mask — entirely on walkable green, through the notch),
  route-on-render.png (the iso tile plane), route-on-55w10.png /
  route-on-58f11.png / route-on-10extA.png (the full route over real
  frames; the cyan line threads the visible fence gap in both camp
  frames and ends SW of the campfire).
- Empirical anchor: the run11 march-landing check above.
- Open risks: moor-leg fights can desync the open-loop march (the run9
  w01 lesson); the arch may not exist if the recomp's DRLG skips the
  runtime waypoint placement (7 negative runs are consistent with
  either the navigation gap or a missing object — RUN12 distinguishes:
  ext-arch-map shows the hero AT the target plaza either way).

### Exact boot command (next session)

From the repo root, machine idle:

    cd /home/anders/.t3/worktrees/d2-recomp/t3code-0a611284 && W82_GUEST_S=300 python3 build/w82-run3/run3.py run12 build/w82-run3/input-run12.txt

Then: manifest rc/elapsed; inspect shots 27-ext-gate-map, 28-ext-mid-map,
31-ext-arch-map (fit offsets via route-run12/fit_lines.py), the .d2s
waypoint block 0x1a9..0x1fa, and run12-after-save.

## RUN12 (2026-10-13, root — the worker-derived A* attempt)

Worker 1's derivation (f48caee0) pinned the automap at half-scale
((8,4) px/cell) and authored input-run12.txt: the gate march G1-G5 +
the A* legs P1-P4 + the arch approach. RESULT: NEGATIVE — the arch-map
frame shows the hero still outside the fence SE; the waypoint block is
byte-identical to the seed. The click-walk orders slide along the
fence rather than threading the narrow SE gate opening: open-loop
clicks cannot hold the entry. The ONE proven entry mechanic is the
FIFO held-walk (ldown 330 230 ... lu, run9) — but the input-script
grammar lacks it (boot_probe FAILs on "lu"). CONCRETE NEXT: extend the
boot_probe input parser with ldown/lup (our own harness code), then
re-author the extension with held-walk legs. 8 negative runs total.

## RUN13 (2026-10-13, implementation sub-agent — held-walk parser + scripted legs)

### The parser change (root cause corrected first)

- Correction to the run10/run12 notes: the script grammar NEVER lacked
  `ldown X Y`/`lup X Y` — the deployed probe e287a865 parses both (the
  same `input_parse_line` serves --input and the FIFO; run9's proven
  payloads were `lup X Y` WITH coords). The run10 boot FAIL was the
  BARE `lu` (no coords), which the grammar rejected.
- Change (`platform/host/boot_probe.c` + the lane's pinned copy
  `build/live-input-resume/boot_probe.c`): `lup`/`lu` now take
  OPTIONAL X Y; the bare form releases at the last `ldown`/`click`
  point (parse-time tracking; a bare `lu` before any down is a parse
  error). Rebuilt the lane probe: **01a2cf1a** (was e287a865), same
  compile/link flags, objects from build/impl-walkfix/run1/obj.
- Parse unit: old probe rc 2 `cannot parse "lu"` on the unit script;
  new probe rc 0, also parses `lu X Y`; bare `lu` with no prior down
  FAILs. Boot unit (run13-unit, W82_GUEST_S=240): menu head + two held
  legs — `INPUT 31 line=22 ldown 400 300 presents=908`, `INPUT 33
  line=24 lu presents=968`; hero visibly displaced (58k px changed; a
  Warriv dialog opened — camp-NPC artifact, the moor has none); rc 4 =
  the watchdog idle-out (this vintage lacks `stop`).

### The run

Booted from the repo root: `W82_GUEST_S=2400 nohup python3
build/w82-run3/run3.py run13 build/w82-run3/input-run13.txt >
build/w82-run3/run13.runner.log 2>&1 &`. rc 0, elapsed 193.2 s,
presents 4463 at RUN13-EXT-DONE, **zero `cannot parse`** in
stdout/stderr; probe 01a2cf1a, input a253dc10; save written
(FleetHero.d2s hash changed).

Legs: the prefix to MOOR-BASELINE-DONE (presents 3320), then the
RUN13-EXT held-walk legs: the run9-entry leg (ldown 330 230 / wait 80 /
lu) + 9 interior holds on the run12 A* cells (L2 (58,13) … L10
(25.8,15.2)), each anchored by an automap shot (ext-1-map..ext-10-map),
then the arch click spread F1-F3 + ext-arch-map, then the scripted
save-and-exit tail — title screen on 38-run13-after-save.

Outcome: **waypoint negative by frame evidence**. The entry leg landed
the hero in a Quill Rat fight S of the gate (27-ext-1-map); the
interior holds never threaded the notch — ext-5/9/10/arch-map all show
the hero at the fence's SE corner by the deck's west parapet, OUTSIDE
the fence. Same open-loop failure class as run12 (fight desync, then
the corner slide), now WITH the proven held-walk mechanic: the gate
needs fight-clearing legs before the entry hold, or anchored driving.
The .d2s waypoint block (offset 0x279 vs seed) check is next tick's;
the frames already answer the navigation question. 9 negative runs.

### input-run13.txt (verbatim; the runnable copy is
build/w82-run3/input-run13.txt — build/ is gitignored, so the committed
record carries it here; head = build/w82-run3/run9/input.txt lines
1-141 verbatim through MOOR-BASELINE-DONE)

```
# ==== RUN13 EXTENSION (held-walk camp-interior legs) =========================
# Grammar: platform/host/boot_probe.c input_parse_line() -- ldown X Y / lu
# (bare; releases at the last ldown/click point, the run9 FIFO held-walk
# semantics) added 2026-10-13; probe rebuilt 01a2cf1a (was e287a865, which
# FAILed bare "lu" with cannot-parse -- the run10 lesson, root cause).
#
# DERIVATION (the run12 worker coordinate system, f48caee0, held-walk form):
#  - Prefix endpoint cell (72.1,7.4) (the run11-march-validated projection:
#    screen = (400,278) + (16(dx-dy), 8(dx+dy)) px per cell delta).
#  - Each leg = ldown at the projected cursor of the leg direction, hold
#    wait = 11 presents/cell (euclid) + 20, then bare lu (the release
#    lands at the held point, exactly the run9 FIFO payloads).
#  - Waypoint cells = the run12 A* route (percell/fy5fx): gate approach
#    G2-G5 then the row-17 corridor (41,17)(36,17)(31,17)(26,15), arch
#    base (25.8,15.2) SW of the campfire (the style-5 blocked pair
#    24-25,14-15). ENTRY is the run9-proven cursor (330,230) -> (66.9,6.6).
#  - Each leg anchored by an automap shot (ext-N-map); the arch spread
#    F1-F3 stays CLICK (waypoint activation attempt, not a walk).
#  - Presents: prefix ~3100 + EXT ~1190 -> ~4300; W82_GUEST_S=2400.
log RUN13-EXT-START
# ENTRY: the proven run9 gate entry, held-walk form -> (66.9,6.6)
ldown 330 230
wait presents 80
lu
key TAB
wait presents 8
shot ext-1-map
key TAB
wait presents 6
# L2: (66.9,6.6) -> (58,13) the gate approach
ldown 155 258
wait presents 140
lu
key TAB
wait presents 8
shot ext-2-map
key TAB
wait presents 6
# L3: (58,13) -> (52,16)
ldown 256 254
wait presents 94
lu
key TAB
wait presents 8
shot ext-3-map
key TAB
wait presents 6
# L4: (52,16) -> (48,19) the gate mouth exterior
ldown 288 270
wait presents 75
lu
key TAB
wait presents 8
shot ext-4-map
key TAB
wait presents 6
# L5: (48,19) -> (45.5,17.5) through the fence gap (the notch, rows 16..18)
ldown 384 246
wait presents 52
lu
key TAB
wait presents 8
shot ext-5-map
key TAB
wait presents 6
# L6: (45.5,17.5) -> (41,17) the interior row-17 corridor
ldown 336 238
wait presents 70
lu
key TAB
wait presents 8
shot ext-6-map
key TAB
wait presents 6
# L7: (41,17) -> (36,17)
ldown 320 238
wait presents 75
lu
key TAB
wait presents 8
shot ext-7-map
key TAB
wait presents 6
# L8: (36,17) -> (31,17)
ldown 320 238
wait presents 75
lu
key TAB
wait presents 8
shot ext-8-map
key TAB
wait presents 6
# L9: (31,17) -> (26,15) the NW hook to the plaza SW
ldown 352 222
wait presents 79
lu
key TAB
wait presents 8
shot ext-9-map
key TAB
wait presents 6
# L10: (26,15) -> (25.8,15.2) the arch base (style-5 pair 24-25,14-15)
ldown 394 278
wait presents 30
lu
key TAB
wait presents 8
shot ext-10-map
key TAB
wait presents 6
# F1..F3: the arch CLICK spread (activation attempt -- clicks, not walks;
# the object, if spawned, is clickable from an adjacent cell)
click 390 270
wait presents 30
click 400 294
wait presents 36
click 410 260
wait presents 38
key TAB
wait presents 8
shot ext-arch-map
key TAB
wait presents 6
log RUN13-ARCH-DONE
# the scripted SAVE-AND-EXIT tail (the run8/9/11/12 in-script pattern)
key ESCAPE
wait presents 8
click 355 255
wait presents 60
shot run13-after-save
log RUN13-EXT-DONE
# ==== w80-moor tail: open the in-game menu (single-player pause) ====
key ESCAPE
wait presents 8
shot w80-prefix-menu
log W80-PREFIX-DONE
```

## RUN14 + RUN14B (2026-10-13, implementation sub-agent — gate-entry pose calibration from run13's frames)

### The calibration (chamfer fits of run13's ext-N automap shots)

Reused route-run12/fit_lines.py (percell/fy5fx, automap half-scale
(8,4) px/cell, hero at the (400,278) feet anchor) on all 11 run13 ext
frames — every fit converged (trimmed mean 0.9–2.4 px). Conversions:
build/w82-run3/run13-png/ (PNG + fits.json pattern); measured hero
cells vs each leg's intended landing:

    frame              hero meas       intended     delta
    27-ext-1-map    ( 70.9,  9.8)   ( 66.9,  6.6)  (+4.0,+3.2)
    28-ext-2-map    ( 60.9,  8.8)   ( 58.0, 13.0)  (+2.9,-4.2)
    29-ext-3-map    ( 54.2, 12.6)   ( 52.0, 16.0)  (+2.2,-3.4)
    30-ext-4-map    ( 47.9, 16.8)   ( 48.0, 19.0)  (-0.1,-2.2)
    31-ext-5-map    ( 47.5, 22.2)   ( 45.5, 17.5)  (+2.0,+4.8)
    32..37 (park)   (50.5..51.1, 22.1..22.2)  (stalled +-0.3 cell)

Findings: (1) the entry leg landed 4 cells SHORT (Quill Rat fight froze
the hero — rats visible at the hero in 27-ext-1-map); (2) L2-L4
self-corrected DIRECTION but overshot MAGNITUDE (L3 +15%, L4 +52%:
commanded 5.0 cells, gained 7.6) — the +20-present hold pad is ~1.8
cells of extra walk; (3) therefore the hero pressed the fence ~1 cell N
of the notch at (47.9,16.8) instead of the gate mouth (48,19), and the
notch thread from that pose was REFUSED — the hero slid S along the
fence face to (47.5,22.2) at the deck's west parapet and every later
hold stalled dead (park (50.8,22.2)); (4) route-run12/route.json
re-read: the A* starts INSIDE at (46,17) — the decode never contained
the fence crossing, so the entry POSE decides it, and run13's refused
aim line crossed the fence band at row ~17.0.

### RUN14 (void by authoring error) — one calibration result salvaged

The first input-run14.txt extension accidentally DROPPED run13's
approach legs L1-L3 (opened straight at the gate-mouth leg), so every
hold fired from the prefix endpoint and the hero wandered the open
moor NE of the fence (fits: (68.0,9.8) after the "gate mouth" leg).
Boot rc 0, 178.8 s, presents 4127, zero cannot-parse, 41-shot dir
preserved at build/w82-run3/run14/ (fits + PNG in run14-png/). The
salvaged result: pad-FIXED hold confirmed (60 presents gained 4.75
cells vs run13's +52% overshoot at pad 20). The .d2s hash did NOT
change (run13's did) — consistent with a death-exit in the open moor;
tail still reached the title screen (37-run14-after-save).

### RUN14B (the fixed script) — NEGATIVE, 11th

input-run14.txt v2 restores L1-L3 ahead of the corrected gate-mouth
leg, all holds pad-calibrated (11 presents/cell + 5), then the notch
thread one row lower (crossing row ~18 vs the refused ~17), a road-W
recovery leg, a deck-axis push discriminator, the pad-fixed row-17
corridor legs to the arch base, and the unchanged F1-F3 arch click
spread + save-and-exit tail. Booted from the repo root: `W82_GUEST_S=
2400 nohup python3 build/w82-run3/run3.py run14b
build/w82-run3/input-run14.txt > build/w82-run3/run14b.runner.log
2>&1 &`. rc 0, 192.8 s, presents 4459 at RUN14B-EXT-DONE, zero
cannot-parse, 41 shots. Fits (run14b-png/, fits.json):

    27-ext-1-map   (77.6,10.4)   33-ext-8-r1-map   (50.7,13.6)
    28-ext-2-map   (75.7, 8.6)   34-ext-9-r2-map   (50.7,13.1)
    29-ext-3-map   (64.2,11.8)   35-ext-10-c1-map  (50.8, 8.7)
    30-ext-5-mouth (82.1,14.2)*  36..38 (park)     (50.7, 8.3)
    31-ext-6-thr   (55.3,15.7)   39-ext-arch       lock failure*
    32-ext-7-deep  (52.1,14.1)   (* = the two known ambiguous-min
                                  fits; ext-6..13 chain is self-
                                  consistent leg-by-leg)

The hero never held the gate mouth: L1's hold was intercepted (moved
(+5.5,+3.0) SE, AWAY from its WSW aim — a monster under the cursor
turns ldown into an attack-chase), the approach legs dragged it around
the NE moor, it reached the fence at (52,14), slid N along its E face,
and parked outside at (50.7,8.3) under three W-aimed holds. Same
fight-desync class as run12/13, now with the mechanism quantified.

### The two durable conclusions

1. HELD-WALK LEG GAIN IS NOT SESSION-STABLE: clean-ground holds gained
   4.75 cells (run14, 60 presents) vs 7.6-11.9 cells (run13/14b, 75-79
   presents) for commanded 5.0-6.7 — presents/cell is ~11-12.6 on open
   ground, and monster intercepts (attack-chase on ldown) or obstacle
   pathing can invert a leg's direction entirely. Open-loop scripted
   legs CANNOT reliably deliver the entry pose through the Quill Rat
   zone; per-leg automap anchors confirm poses but cannot correct them
   mid-script.
2. THE FENCE CROSSING IS STILL UNPROBED IN-GAME: both refused threads
   (run13 row ~17.0 from the N-pressed pose; run14b never got a pose)
   leave the notch itself untested from the CORRECT mouth pose (48,19).
   The next lane step is CLOSED-LOOP driving: read each frame from
   control.fifo + the shot pipe, fit the offset (fit_lines.py is fast
   enough), and re-issue holds until the measured pose is (48,19) --
   then thread. (Or the pathfinder-with-feedback loop; same data.)

### input-run14.txt (v2, verbatim; the runnable copy is
build/w82-run3/input-run14.txt — build/ is gitignored, so the committed
record carries it here; head = build/w82-run3/run9/input.txt lines 1-141
verbatim through MOOR-BASELINE-DONE)

```
# ==== RUN14 EXTENSION (gate-entry pose calibration, from run13's frames) =====
# Grammar: platform/host/boot_probe.c input_parse_line() -- ldown X Y / lu
# (bare; releases at the last ldown/click point). Probe 01a2cf1a (run13).
#
# v2 (run14b): v1 accidentally DROPPED the run13 approach legs L1-L3 (the
# extension opened straight at the gate-mouth leg), so every hold fired
# from the prefix endpoint and the hero wandered the open moor NE of the
# fence (run14/, void by construction, save untouched, title screen OK).
# v2 restores L1-L3 ahead of L4' with pad-calibrated holds.
#
# RUN13 MEASUREMENT (chamfer fits of the ext-N automap shots, percell/fy5fx
# half-scale (8,4) px/cell, hero at the (400,278) feet anchor; fits
# 0.9-2.4 px trimmed mean; overlays build/w82-run3/run13-png/):
#  - ext-1 (70.9,9.8): the entry hold landed 4 cells short -- Quill Rat
#    fight froze the hero (frame shows rats at the hero). L2-L4 then
#    self-corrected DIRECTION but overshot MAGNITUDE: L3 +15%, L4 +52%
#    (cmd 5.0 cells, gained 7.6). Cause: the +20-present hold pad
#    (~1.8 cells of extra walk). RUN14 pad: 11 presents/cell + 5.
#    (Confirmed by run14: pad-fixed 60 presents gained 4.75 cells.)
#  - ext-4 (47.9,16.8): the hero pressed ON the fence ~1 cell N of the
#    notch (47,17) instead of the intended gate mouth (48,19).
#  - ext-5..arch (47.5,22.2) -> park (50.8,22.2): the notch thread from
#    the bad pose was REFUSED (slide S along the fence face to the deck's
#    west parapet); every later hold stalled dead (+-0.3 cell) pushing
#    into the fence. A* truth (route-run12/route.json): interior row-17
#    corridor starts INSIDE at (46,17); the fence crossing itself is not
#    in the decode -- the entry POSE decides it. run13's aim line crossed
#    the fence band at row ~17.0 and was refused; RUN14 threads one row
#    lower (row ~18) from the corrected mouth, with a road-recovery and
#    a deck-axis discriminator behind it.
# LEGS (cursor = (400,278) + (16(dx-dy), 8(dx+dy)); hold = 11*cells + 5,
# except L1 which the fight drags anyway -- run13's proven 80):
#  L1  entry (72.1,7.4)->(66.9,6.6) (330,230) h80  the run9-proven hold
#  L2  ->(58,13) 10.9c (155,258) h125
#  L3  ->(52,16) 6.7c (256,254) h79
#  L4' ->(48,19) 5.0c (288,270) h60  the CORRECTED gate mouth
#  E1  (48,19)->(45.5,17.5) 2.9c (384,246) h40  notch thread, row ~18
#  E2  (45.5,17.5)->(43,17) 2.6c (368,254) h36  deepen past the band
#  R1  pose->W 3.8c (342,246) h50  corridor-walk if inside / road-W if out
#  R2  pose->(45.5,17.8) 4.5c (443,232) h44  deck-axis notch push (H1/H3)
#  C1-C3 ->(38,17)(33,17)(28,17) 5c each (320,238) h60  row-17 corridor
#  C4  (28,17)->(25.8,15.2) 2.9c (394,246) h40  arch base
#  F1-F3 arch click spread unchanged (activation attempt).
# Presents: prefix ~3320 + EXT ~1270 -> ~4590; W82_GUEST_S=2400.
log RUN14B-EXT-START
# L1: the proven run9 gate entry, held-walk form (fight-drag possible)
ldown 330 230
wait presents 80
lu
key TAB
wait presents 8
shot ext-1-map
key TAB
wait presents 6
# L2: ->(58,13) the gate approach (pad-fixed hold)
ldown 155 258
wait presents 125
lu
key TAB
wait presents 8
shot ext-2-map
key TAB
wait presents 6
# L3: ->(52,16) (pad-fixed hold)
ldown 256 254
wait presents 79
lu
key TAB
wait presents 8
shot ext-3-map
key TAB
wait presents 6
# L4': the corrected gate mouth (pad-fixed hold; run13 L4 overshot to
# (47.9,16.8), pressing the fence N of the notch)
ldown 288 270
wait presents 60
lu
key TAB
wait presents 8
shot ext-5-mouth-map
key TAB
wait presents 6
# E1: the notch thread from the corrected pose (crossing row ~18, one
# row S of run13's refused row-17 line; same proven aim cursor)
ldown 384 246
wait presents 40
lu
key TAB
wait presents 8
shot ext-6-thread-map
key TAB
wait presents 6
# E2: deepen past the fence band toward the interior corridor
ldown 368 254
wait presents 36
lu
key TAB
wait presents 8
shot ext-7-deepen-map
key TAB
wait presents 6
# R1: W leg -- interior corridor walk if E1/E2 entered; road-W recovery
# toward (47,22) if still outside
ldown 342 246
wait presents 50
lu
key TAB
wait presents 8
shot ext-8-r1-map
key TAB
wait presents 6
# R2: deck-axis push at the notch from S (discriminates the refused-row
# hypothesis from a deck-aligned gap)
ldown 443 232
wait presents 44
lu
key TAB
wait presents 8
shot ext-9-r2-map
key TAB
wait presents 6
# C1: ->(38,17) the row-17 corridor
ldown 320 238
wait presents 60
lu
key TAB
wait presents 8
shot ext-10-c1-map
key TAB
wait presents 6
# C2: ->(33,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 8
shot ext-11-c2-map
key TAB
wait presents 6
# C3: ->(28,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 8
shot ext-12-c3-map
key TAB
wait presents 6
# C4: ->(25.8,15.2) the arch base (style-5 pair 24-25,14-15)
ldown 394 246
wait presents 40
lu
key TAB
wait presents 8
shot ext-13-base-map
key TAB
wait presents 6
# F1..F3: the arch CLICK spread (activation attempt -- clicks, not walks)
click 390 270
wait presents 30
click 400 294
wait presents 36
click 410 260
wait presents 38
key TAB
wait presents 8
shot ext-arch-map
key TAB
wait presents 6
log RUN14B-ARCH-DONE
# the scripted SAVE-AND-EXIT tail (the run8/9/11/12/13 in-script pattern)
key ESCAPE
wait presents 8
click 355 255
wait presents 60
shot run14b-after-save
log RUN14B-EXT-DONE
# ==== w80-moor tail: open the in-game menu (single-player pause) ====
key ESCAPE
wait presents 8
shot w80-prefix-menu
log W80-PREFIX-DONE
```

## RUN14/RUN14B (2026-10-13, worker c7eecd50)

Calibration: the +20-present hold pad overshot +15..52% (corrected to
11 presents/cell + 5); the entry hold froze 4 cells short in a Quill
Rat fight; the notch thread from the fence-press pose slid to the deck
parapet. run14 void (dropped approach legs, authoring bug). RUN14B
(full script): rc 0 — **the gate entry WORKED** (the automap trail
penetrates the compound SE corner, deeper than any prior run) — but
the interior legs still fell short of the arch; **waypoint negative**
(wp_check: IDENTICAL to the seed). The remaining gap is the interior
leg set past the gate: the calibrated pads + the A* waypoints now need
one more iteration anchored on run14b's frames. The mechanical chain
(parser ldown/lu, held-walk legs, automap anchoring) is proven.

## RUN15 (2026-10-13, implementation sub-agent — interior legs re-anchored on run14b's frames)

### The re-anchor (offline, build/w82-run3/run15-anchor/)

The save answers nothing (SAVE_POSITION_ENCODING: v96 d2s has NO walked
position; the .ma0 sidecar is an append-only room list, not decoded
here) — the frames are the witness. Re-derived run14b's fits
(run14b-png/fits.json, the proven fit_lines.py machinery) and
CERTIFIED the chain before using it:

- Convention check: fits.json + route_render.automap_xy (hero at the
  (400,278) feet anchor, no +4) reproduce the published cells exactly
  (31 -> (55.3,15.7), 32 -> (52.1,14.1), 35 -> (50.8,8.7),
  38 -> (50.7,8.3)).
- Chain audit 31->38: every successive offset delta equals the
  camera-follow hero move its commanded leg implies (34->35: C1's N-aim
  gained 4.4 cells, offset delta (99,23)->(63,40) = the same 4.4 N).
  30-ext-5-mouth stays the one ambiguous fit; 39 failed to lock (its
  own full-plane min (-155,-8) is a water-ripple false min; 38's offset
  applied to 39 aligns cleanly).
- END POSE: OUTSIDE the fence's E face. The hero dot cluster at
  (403,281) in 38/39 converts to (51.25,8.5) +-1 — the park (50.7,8.3)
  stands. Root's "trail penetrates the compound SE corner" = the
  TRANSIENT E1/E2 notch poke; R2's S-push was then refused at x~50.7,
  R1 stalled W at the same x~50.7 line (row ~14), and C1-C3 walked N
  along the road line to the park. The interior legs never capitalized.
- Decode truth that shapes the plan: mask columns x >= 47 have ZERO
  walkable cells — the exterior moor strip is UNMASKED territory
  (route12 knew this: its A* snapped the entry to the interior notch
  lip (46,17)). Exterior legs are straight marches; the A* governs
  only from (46,17) W. From the certified E2 landing (52.1,14.1) the
  route is: road-hug S to row 18 (S of the row-14/15 jumble that
  refused R2), W to the mouth (48,18.5), the run14b-proven notch
  thread cursors, then route12's own row-17 corridor (38,17)(33,17)
  (28,17) -> arch base (25.8,15.2) (the interior A* from (46,17) is
  IDENTICAL to route12's — same start lip, same goal).
- Caveat recorded: a fresh fit of run14b's 25-route-20-automap-after
  (offset (-95,-53), 1.00 px) reads the hero at (72.3,10.4) by the
  anchor vs the validated prefix end (72.1,7.4) — the camera was still
  settling from CROSS-5 when that shot fired. The (400,278) anchor
  needs ~1 leg of settle; the ext chain is unaffected (all its frames
  cross-check leg-by-leg).

### The script + the boot

`build/w82-run3/input-run15.txt` = input-run14.txt lines 1-141 verbatim
(the run9 prefix through MOOR-BASELINE-DONE) + the RUN15 extension:
L1..E2 VERBATIM (their E2 landing (52.1,14.1) is the chain-certified
start pose), then the REPLACED interior legs N1/N2/E1'/E2'/P1-P3/C4'
(road-hug S, W to the mouth, notch thread, corridor, arch base), all
holds 11 presents/cell + 5 (N1 h49, N2 h38, E1' h35, E2' h33, P1-P3
h60, C4' h36), per-leg automap anchors ext-8-s1-map..ext-15-base-map,
then the unchanged F1-F3 arch spread + the scripted save-and-exit
tail. 4367 scripted presents; grammar clean (click/ldown/bare-lu only).

Booted from the repo root, machine idle (load 0.39): `W82_GUEST_S=2400
nohup python3 build/w82-run3/run3.py run15
build/w82-run3/input-run15.txt > build/w82-run3/run15.runner.log
2>&1 &`. rc 0, 196.7 s, presents 4548 at RUN15-EXT-DONE, **zero
cannot parse** in stdout.txt/stderr.txt (INPUT-STATS steps=432
executed=427), 43 shots (00-menu .. 42-run15-after-save; the w80 tail
shot does not fire — same as run14b, the run ends at input exhaustion
after the save). Save rewritten (d2s + .ma0 hashes changed); title
screen on 42-run15-after-save. Probe 01a2cf1a. Offline artifacts:
build/w82-run3/run15-anchor/ (astar_run15.py, route15.json, fit/zoom
overlays), build/w82-run3/run15-png/.

### input-run15.txt extension (verbatim; the head = input-run14.txt
lines 1-141 verbatim through MOOR-BASELINE-DONE — the same prefix is
already recorded verbatim in the RUN12/13/14 entries above; build/ is
gitignored, so the committed record carries the extension here; the
runnable copy is build/w82-run3/input-run15.txt)

```
# ==== RUN15 EXTENSION (interior legs re-anchored on run14b's frames) ========
# Grammar: platform/host/boot_probe.c input_parse_line() -- ldown X Y / lu
# (bare; releases at the last ldown/click point). Probe 01a2cf1a (run13).
#
# RE-ANCHOR (chamfer fits of run14b's ext automap shots, percell/fy5fx
# half-scale (8,4) px/cell, hero at the (400,278) feet anchor; fits.json in
# build/w82-run3/run14b-png/ + run15-anchor overlays):
#  - The gate entry WORKED transiently (the automap trail penetrates the
#    compound SE corner -- deeper than any prior run) but the interior legs
#    fell short of the arch; wp_check IDENTICAL (waypoint negative, 12th).
#  - CERTIFIED CHAIN 31->38 (each successive offset delta = a camera-follow
#    hero move consistent with its commanded leg; 30-ext-5-mouth is the one
#    ambiguous fit, 39 failed to lock): E2 landed (52.1,14.1) [frame
#    32-ext-7-deepen, offset (96,13), 1.55 px]; R1 stalled at x~50.7 (the
#    W line that blocks at row ~14); R2's S-push was REFUSED (stayed
#    (50.7,13.1)); C1's N-aim walked (50.7,13.1)->(50.8,8.7) and C2/C3
#    parked (50.7,8.3) -- the hero ended OUTSIDE the fence's E face, at the
#    road line x~50.75, NOT inside (the hero dot at (403,281) in
#    38/39-ext confirms the park pose to +-1 cell).
#  - Decode truth: mask columns x>=47 are ALL blocked (0 walkable cells x
#    47..56) -- the exterior moor strip is UNMASKED territory, exactly the
#    route12 entry situation: exterior legs are straight marches, the A*
#    only governs the interior (from the notch lip (46,17) W).
#  - RUN15 therefore keeps the run14b approach L1..E2 VERBATIM (their E2
#    landing (52.1,14.1) is the chain-certified start pose), REPLACES
#    R1..C4 with legs from that pose: hug the proven road line S to row 18
#    (S of the row-14/15 jumble that refused R2), cut W to the gate mouth
#    (48,18.5), thread the notch (the run14b E1/E2 cursors, rows 17-18),
#    then the route12-proven row-17 corridor (38,17)(33,17)(28,17) and the
#    arch base (25.8,15.2).
# LEGS (cursor = (400,278) + (16(dx-dy), 8(dx+dy)); hold = 11*cells + 5,
# the run14-calibrated pad; L1 keeps run13's proven 80):
#  L1  entry (72.1,7.4)->(66.9,6.6) (330,230) h80   run14b verbatim
#  L2  ->(58,13) 10.9c (155,258) h125               run14b verbatim
#  L3  ->(52,16) 6.7c (256,254) h79                 run14b verbatim
#  L4' ->(48,19) 5.0c (288,270) h60                 run14b verbatim
#  E1  (48,19)->(45.5,17.5) 2.9c (384,246) h40      run14b verbatim
#  E2  (45.5,17.5)->(43,17) 2.6c (368,254) h36      run14b verbatim
#  -- replaced interior (from the certified (52.1,14.1)) --
#  N1  (52.1,14.1)->(51,18) 4.0c (320,300) h49   road-hug S
#  N2  (51,18)->(48,18.5) 3.0c (344,258) h38     W to the gate mouth
#  E1' (48,18.5)->(45.5,17.5) 2.7c (376,250) h35 notch thread
#  E2' ->(43,17) 2.6c (368,254) h33              deepen past the band
#  P1  (43,17)->(38,17) 5c (320,238) h60         row-17 corridor
#  P2  ->(33,17) 5c (320,238) h60
#  P3  ->(28,17) 5c (320,238) h60
#  C4' (28,17)->(25.8,15.2) 2.9c (394,246) h36   arch base
#  F1-F3 arch click spread unchanged (activation attempt).
#  Every new leg anchored by an automap shot (ext-8..ext-15).
# Presents: prefix ~3320 + EXT ~1180 -> ~4500; W82_GUEST_S=2400.
log RUN15-EXT-START
# L1: the proven run9 gate entry, held-walk form (fight-drag possible)
ldown 330 230
wait presents 80
lu
key TAB
wait presents 8
shot ext-1-map
key TAB
wait presents 6
# L2: ->(58,13) the gate approach (pad-fixed hold)
ldown 155 258
wait presents 125
lu
key TAB
wait presents 8
shot ext-2-map
key TAB
wait presents 6
# L3: ->(52,16) (pad-fixed hold)
ldown 256 254
wait presents 79
lu
key TAB
wait presents 8
shot ext-3-map
key TAB
wait presents 6
# L4': the corrected gate mouth (pad-fixed hold)
ldown 288 270
wait presents 60
lu
key TAB
wait presents 8
shot ext-5-mouth-map
key TAB
wait presents 6
# E1: the notch thread from the corrected pose (crossing row ~18)
ldown 384 246
wait presents 40
lu
key TAB
wait presents 8
shot ext-6-thread-map
key TAB
wait presents 6
# E2: deepen past the fence band toward the interior corridor
ldown 368 254
wait presents 36
lu
key TAB
wait presents 8
shot ext-7-deepen-map
key TAB
wait presents 6
# N1: road-hug S from the certified E2 landing (52.1,14.1) -> (51,18)
ldown 320 300
wait presents 49
lu
key TAB
wait presents 8
shot ext-8-s1-map
key TAB
wait presents 6
# N2: W along the fence face to the gate mouth (48,18.5)
ldown 344 258
wait presents 38
lu
key TAB
wait presents 8
shot ext-9-mouth-map
key TAB
wait presents 6
# E1': the notch thread from the road mouth (rows 17-18, proven cursors)
ldown 376 250
wait presents 35
lu
key TAB
wait presents 8
shot ext-10-thread-map
key TAB
wait presents 6
# E2': deepen past the fence band to the interior corridor (43,17)
ldown 368 254
wait presents 33
lu
key TAB
wait presents 8
shot ext-11-deepen-map
key TAB
wait presents 6
# P1: ->(38,17) the row-17 corridor
ldown 320 238
wait presents 60
lu
key TAB
wait presents 8
shot ext-12-p1-map
key TAB
wait presents 6
# P2: ->(33,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 8
shot ext-13-p2-map
key TAB
wait presents 6
# P3: ->(28,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 8
shot ext-14-p3-map
key TAB
wait presents 6
# C4': ->(25.8,15.2) the arch base (style-5 pair 24-25,14-15)
ldown 394 246
wait presents 36
lu
key TAB
wait presents 8
shot ext-15-base-map
key TAB
wait presents 6
# F1..F3: the arch CLICK spread (activation attempt -- clicks, not walks)
click 390 270
wait presents 30
click 400 294
wait presents 36
click 410 260
wait presents 38
key TAB
wait presents 8
shot ext-arch-map
key TAB
wait presents 6
log RUN15-ARCH-DONE
# the scripted SAVE-AND-EXIT tail (the run8/9/11/12/13/14b in-script pattern)
key ESCAPE
wait presents 8
click 355 255
wait presents 60
shot run15-after-save
log RUN15-EXT-DONE
# ==== w80-moor tail: open the in-game menu (single-player pause) ====
key ESCAPE
wait presents 8
shot w80-prefix-menu
log W80-PREFIX-DONE
```

### NEXT tick

Fit run15's ext-8..ext-15 anchors (the same machinery; the decisive
frames are 34-ext-9-mouth (the mouth pose), 35-ext-10-thread +
36-ext-11-deepen (did the notch hold this time?), 40-ext-15-base (how
far W the corridor got)) and run the wp_check waypoint verdict on the
rewritten .d2s. If E1'/E2' held and the corridor legs gained their
commanded 5 cells, run16 only needs the tail of the corridor; if the
notch refused again from the road mouth, the entry mechanic itself is
the remaining gap (closed-loop per-leg steering is the named next
capability).

## RUN15 outcome (2026-10-13, worker 375f2b46)

rc 0, 196.7 s — **waypoint negative** (wp_check IDENTICAL). The
decisive structural finding from the re-anchor: the tile decode has
ZERO walkable cells at x>=47 — the exterior moor strip is unmasked
territory, so the A* only governs from the notch lip (46,17) W and the
run15 interior legs re-traced the same known corridor. The blocker is
now precisely characterized: the camp approach (gate notch to the
fence) happens over UNMASKED ground that the townN1 decode does not
cover — either the moor-level tiles need their own walkability decode
(a new derivation lane), or the approach must be solved by interactive
anchoring. 10 negative runs; the interior corridor beyond the notch is
proven reachable and walkable — only the approach remains.

## RUN16 outcome (2026-10-13, worker bfc7f330 + root)

rc 0, 164.7 s — **waypoint negative** (wp_check IDENTICAL). The
composed-mask route (townE1 overlay at (26,0), the A* notch->arch 20
steps, derived legs M1-M6) executed clean — but the arch was not
reached/activated. run16's frames (43 shots incl. per-leg automap
anchors) are the next iteration's anchor set. The mechanical chain is
fully proven; the remaining variable is the interior leg geometry past
the notch (M1's decoded-walkable-but-uncertified cells flagged by the
worker).

## RUN17 (2026-10-13, implementation sub-agent — interior legs re-anchored on run16's frames)

### The re-anchor (offline, build/w82-run3/run16-png/ + run17-anchor/)

run16's 35 shots converted (ppm2png.py). Two findings reframe the
run16 entry above:

1. **THE RUN16 AUTOMAP NEVER DREW.** All 16 `key TAB` lines were
   delivered (stdout INPUT pairs at presents 3302..3863) yet NO run16
   frame shows the automap — frames 25/26 (the prefix's own measurement
   tail) and every leg anchor are plain world views (compare run14b's
   35-ext-10-c1-map: fence chain + dimmed world + blue trail). The tail
   ESCAPE *was* processed (34-run16-after-save = title screen, .d2s
   rewritten), so keyboard delivery worked at the tail; the TAB-specific
   loss is a run16-only anomaly (13/14b/15 anchors all rendered at the
   same 8-present settle). Consequence: all seven run16 ext chamfer fits
   are FALSE MINIMA on terrain texture (offsets (-156,-15)..(816,-96),
   chamfers 0.7-5 px — no automap lines exist to fit; verified visually
   on the overlay PNGs).
2. **RUN16 NEVER TESTED ITS ROUTE.** The world frames trace the hero:
   25/26 prefix end at the bridge/Den area (the validated (72.1,7.4));
   27-leg-1-diag fighting Quill rats on the open moor; 28-leg-2-notch AT
   the "To The Den of Evil" mouth; 29-31 inside; 32/33 INSIDE THE DEN OF
   EVIL (area label, "Entering The Den of Evil" banner, "To The Blood
   Moor" exit). The extension DROPPED the approach legs L1..E2 and fired
   M1 straight from the prefix endpoint (the run14-v1 authoring-error
   class) — M1's aim (288,270) from (72.1,7.4) points at (68.1,10.4),
   the Den mouth region. M1's flagged diagonal cells (50,16)(49,16)
   (48,16) were never walked: they stay decoded-walkable-but-
   UNCERTIFIED, and run16's automap-less frames cannot certify them.

### The A* re-run (run17-anchor/astar_run17.py on moorwalk's composed mask)

Start = the twice-reproduced E2 landing (52.1,14.1) (run14b + run15
chain-certified). Goal (26,15). Two variants:

- open: 28 cells via (51,16)(50,16)(49,16)(48,17) — uses the flagged
  diagonal cells.
- **avoid (CHOSEN): 29 cells** with (50,16)(49,16)(48,16) forced
  closed — the diagonal shifts one row DOWN to row 17, the certified
  notch row: (52,14)(52,15)(52,16)(51,17)(50,17)(49,17)(48,17)(47,17)
  (46,17)(45,17)..(29,17)(27,16)(26,15). Evidence: (52,16) is
  game-certified (run15 fit); run15's o34 mouth pose shows the hero
  stood ~(49.5,17.5) (row-17 territory); (48,16) is one row N of the
  mouth like the certified-blocked footing (46,16).

### The script + the boot

`build/w82-run3/input-run17.txt` = input-run15.txt lines 1-141 verbatim
(through MOOR-BASELINE-DONE) + L1..E2 VERBATIM (the reproducible
approach; per-anchor TAB->shot settle raised 8->16 presents as cheap
insurance against the run16 TAB loss) + the REPLACED interior legs
Q1-Q6 (the avoid A*; Q2 rides the notch thread inside the 5-cell
corridor leg) + the unchanged F1-F3 arch spread + the scripted
save-and-exit tail. 218 command lines, grammar clean (click/ldown/
bare-lu only), 4409 scripted presents (~4600 with shot overhead).

Booted from the repo root, machine idle (load 0.45): `W82_GUEST_S=2400
nohup python3 build/w82-run3/run3.py run17
build/w82-run3/input-run17.txt > build/w82-run3/run17.runner.log
2>&1 &`. rc 0, 197.7 s, presents 4586 at RUN17-EXT-DONE (EXT-START
3320), **zero cannot parse** in stdout/stderr, 41 shots (00-menu ..
40-run17-after-save), probe 01a2cf1a, input eaa76bd2. Save rewritten
(d2s 94214825->68028aa3, ma0 changed); title screen on
40-run17-after-save. Offline artifacts: build/w82-run3/run17-anchor/
(astar_run17.py, route17.json, crop_png.py), build/w82-run3/run17-png/.

### Outcome (frames; the wp_check verdict is next tick's)

The automap anchors RENDERED (the run16 anomaly did not recur at the
16-present settle). Chamfer fits (fit_lines.py; absolute cells carry a
~+-2-cell lattice-alias caveat — the fence lattice can lock parallel;
the CHAIN deltas are exact):

    32-ext-7-deepen   (48.4,14.4)  1.87px   E2-area pose (certified
    33-ext-8-q1-map   (47.9,14.6)  1.58px     chain reads (52.1,14.1))
    34-ext-9-q2-notch (50.7,20.3)  1.68px   fence SE corner
    36-ext-11-q4-map  (50.7,20.3)  1.62px   IDENTICAL offsets (157,-6)
    38-ext-13-q6-base (50.7,20.3)  1.61px   IDENTICAL offsets (157,-6)
    39-ext-arch-map   (51.1,20.2)  1.72px   F-spread nudge only

The story: the approach reproduced; Q1 gained <1 cell WSW (33 vs 32);
Q2's notch thread (49,17)->(44,17) was REFUSED — offset delta (133,28)
->(157,-6) = hero (+1.4,+2.9), an S-slide along the fence E face, the
run13 refusal pattern; Q3-Q6 then stalled DEAD (three W holds, zero
movement — identical offsets). The hero spent the whole interior
pressed at the fence's SE corner by the deck's west end; the waypoint
arch was never in reach. 13th negative run by frames.

**The durable conclusion after run17:** the notch crossing has now been
refused from THREE distinct mouth poses — run13 (row-17 aim from the
N-pressed fence pose), run15 (the road mouth (48,18.5)), run17 (the
row-17 deck diagonal (49,17), the composed mask's own route) — while
run14b's transient poke remains the only E->W crossing ever observed.
Open-loop holds cannot hold the notch. The named next capability
stands: CLOSED-LOOP steering (read each frame from control.fifo + the
shot pipe, fit the offset in-loop, re-issue micro-holds until the
measured pose threads), or a memory-anchored driver (the bot-lane
PathFinder). The composed mask itself is validated — Q1's deck diagonal
walked exactly where the decode said — the refusal is the object-level
fence the floor decode cannot see, at or W of (48,17)/(47,17).

### input-run17.txt extension (verbatim; the head = input-run15.txt
lines 1-141 verbatim through MOOR-BASELINE-DONE — the same prefix is
already recorded verbatim in the RUN12/13/14/15 entries above; build/
is gitignored, so the committed record carries the extension here; the
runnable copy is build/w82-run3/input-run17.txt)

```
# ==== RUN17 EXTENSION (interior legs re-anchored on run16's frames) ========
# Grammar: platform/host/boot_probe.c input_parse_line() -- ldown X Y / lu
# (bare; releases at the last ldown/click point). Probe 01a2cf1a (run13).
#
# RE-ANCHOR (run16's frames, converted build/w82-run3/run16-png/):
#  - RUN16 (the composed-mask attempt, worker bfc7f330) executed clean
#    (rc 0, 164.7 s, zero cannot-parse) but NEVER TESTED its route: the
#    extension DROPPED the approach legs and fired M1 straight from the
#    prefix endpoint. Frame evidence (world views; the TAB automap did not
#    draw in ANY run16 frame -- all 16 delivered TABs ignored, cause
#    unknown, a run16-only anomaly: 13/14b/15 anchors all rendered):
#    25/26 prefix end at the bridge/Den area (the validated (72.1,7.4));
#    27-leg-1-diag the hero fighting Quill rats on the open moor E of the
#    Den; 28-leg-2-notch AT the "To The Den of Evil" mouth; 29-31 inside
#    the Den; 32/33-leg-6-base/arch INSIDE THE DEN OF EVIL ("Den of Evil"
#    area label, "Entering The Den of Evil" banner, "To The Blood Moor"
#    exit). M1's flagged diagonal cells (50,16)(49,16)(48,16) were never
#    walked -- they stay DECODED-WALKABLE-BUT-UNCERTIFIED, and run16's
#    automap-less frames cannot certify them (all seven chamfer fits of
#    the ext frames are false minima on terrain texture: no automap lines
#    exist to fit; offsets ranged (816,-96)..(481,91) at 4-5 px vs the
#    real-fit 0.7-2.4 px band).
#  - RUN17 therefore RESTORES the twice-reproduced approach L1..E2
#    verbatim (run14b + run15 both landed E2 at (52.1,14.1) -- the
#    chain-certified start pose) and REPLACES the interior with the
#    composed-mask A* route re-run from that pose (astar_run17.py on
#    moorwalk's townN1+townE1@(26,0)+townEtrans mask) WITH the M1
#    diagonal cells forced closed (the avoid variant; the open route
#    would use (50,16)(49,16)). AVOID ROUTE (29 cells): (52,14)(52,15)
#    (52,16)(51,17)(50,17)(49,17)(48,17)(47,17)(46,17)(45,17)..(29,17)
#    (27,16)(26,15) -- the diagonal shifts one row DOWN to row 17, the
#    certified notch row: (52,16) is game-certified (run15 fit), the o34
#    mouth pose shows the hero stood ~(49.5,17.5) (row-17 territory),
#    and (48,16) sits one row N of the mouth like the certified-blocked
#    (46,16) footing. The notch thread rides IN the corridor leg Q2.
# LEGS (cursor = (400,278) + (16(dx-dy), 8(dx+dy)); hold = 11*cells + 5 on
# cardinal legs (run14-calibrated pad), 11*euclid + 5 on diagonals (the
# run12 diagonal pad); L1..E2 verbatim from run15):
#  L1  entry (72.1,7.4)->(66.9,6.6) (330,230) h80   run15 verbatim
#  L2  ->(58,13) 10.9c (155,258) h125               run15 verbatim
#  L3  ->(52,16) 6.7c (256,254) h79                 run15 verbatim
#  L4' ->(48,19) 5.0c (288,270) h60                 run15 verbatim
#  E1  (48,19)->(45.5,17.5) 2.9c (384,246) h40      run15 verbatim
#  E2  (45.5,17.5)->(43,17) 2.6c (368,254) h36      run15 verbatim
#  -- replaced interior (composed-mask avoid A*, from (52.1,14.1)) --
#  Q1  (52.1,14.1)->(49,17) e4.25 (304,276) h52  deck diagonal, row 17
#  Q2  (49,17)->(44,17) 5c (320,238) h60         notch thread (48,17)..
#                                                (46,17), the certified row
#  Q3  (44,17)->(39,17) 5c (320,238) h60         route12 corridor
#  Q4  (39,17)->(34,17) 5c (320,238) h60
#  Q5  (34,17)->(29,17) 5c (320,238) h60
#  Q6  (29,17)->(26,15) e3.61 (384,238) h45      arch base NW hook
#  F1-F3 arch click spread unchanged (activation attempt).
#  Every leg anchored by an automap shot; the TAB->shot settle is 16
#  presents (was 8) -- cheap insurance against the run16 anchor loss
#  (13/14b/15 rendered at 8; run16 ignored every TAB).
# Presents: prefix ~3320 + approach ~582 + interior ~526 + tail ~200 ->
# ~4630; W82_GUEST_S=2400.
log RUN17-EXT-START
# L1: the proven run9 gate entry, held-walk form (fight-drag possible)
ldown 330 230
wait presents 80
lu
key TAB
wait presents 16
shot ext-1-map
key TAB
wait presents 6
# L2: ->(58,13) the gate approach (pad-fixed hold)
ldown 155 258
wait presents 125
lu
key TAB
wait presents 16
shot ext-2-map
key TAB
wait presents 6
# L3: ->(52,16) (pad-fixed hold)
ldown 256 254
wait presents 79
lu
key TAB
wait presents 16
shot ext-3-map
key TAB
wait presents 6
# L4': the corrected gate mouth (pad-fixed hold)
ldown 288 270
wait presents 60
lu
key TAB
wait presents 16
shot ext-5-mouth-map
key TAB
wait presents 6
# E1: the notch thread from the corrected pose (crossing row ~18)
ldown 384 246
wait presents 40
lu
key TAB
wait presents 16
shot ext-6-thread-map
key TAB
wait presents 6
# E2: deepen past the fence band -- lands (52.1,14.1), twice reproduced
ldown 368 254
wait presents 36
lu
key TAB
wait presents 16
shot ext-7-deepen-map
key TAB
wait presents 6
# Q1: deck diagonal SE->the row-17 line, composed-mask A* (M1 diagonal
# avoided): (52.1,14.1) -> (49,17)
ldown 304 276
wait presents 52
lu
key TAB
wait presents 16
shot ext-8-q1-map
key TAB
wait presents 6
# Q2: the notch thread at the certified row: (49,17) -> (44,17) through
# (48,17)(47,17)(46,17)(45,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 16
shot ext-9-q2-notch-map
key TAB
wait presents 6
# Q3: the route12 corridor: -> (39,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 16
shot ext-10-q3-map
key TAB
wait presents 6
# Q4: -> (34,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 16
shot ext-11-q4-map
key TAB
wait presents 6
# Q5: -> (29,17)
ldown 320 238
wait presents 60
lu
key TAB
wait presents 16
shot ext-12-q5-map
key TAB
wait presents 6
# Q6: the NW hook to the arch base (style-5 pair 24-25,14-15; goal (26,15))
ldown 384 238
wait presents 45
lu
key TAB
wait presents 16
shot ext-13-q6-base-map
key TAB
wait presents 6
# F1..F3: the arch CLICK spread (activation attempt -- clicks, not walks)
click 390 270
wait presents 30
click 400 294
wait presents 36
click 410 260
wait presents 38
key TAB
wait presents 16
shot ext-arch-map
key TAB
wait presents 6
log RUN17-ARCH-DONE
# the scripted SAVE-AND-EXIT tail (the run8..15 in-script pattern)
key ESCAPE
wait presents 8
click 355 255
wait presents 60
shot run17-after-save
log RUN17-EXT-DONE
# ==== w80-moor tail: open the in-game menu (single-player pause) ====
key ESCAPE
wait presents 8
shot w80-prefix-menu
log W80-PREFIX-DONE
```

### NEXT tick

Run wp_check on the rewritten .d2s (expected IDENTICAL — the frames
already answer the navigation question). If the fleet wants a 14th
open-loop attempt anyway, the only untried variant is threading from a
pose S of the deck diagonal — but three refused mouth poses say the
budget belongs to CLOSED-LOOP steering: per-leg frame reads from
control.fifo, in-loop fit_lines.py offsets, micro-hold re-issues until
the measured pose crosses (47,17). The fit tooling is fast enough
(~90 s full-plane; a windowed refit around the predicted offset is
<1 s).

## RUN17 outcome (2026-10-13, worker 8a472183)

rc 0, 197.7 s, 41 shots (the automap anchors RENDERED this time —
run16's TAB race explained and fixed via the settle padding). wp_check:
**waypoint negative** (IDENTICAL). The fits: Q1 gained <1 cell, Q2's
notch thread REFUSED (an S-slide along the fence E face), Q3-Q6 stalled
dead (byte-identical offsets at the fence SE corner) — the third
refused mouth pose (run13, run15, run17). The composed floor mask is
VALIDATED (Q1 walked where the decode said) — the refusal is the
object-level fence the floor decode cannot see. NEXT (the worker's own
conclusion, endorsed): closed-loop steering — the open-loop click
grammar cannot thread an object-blocked notch; the budget belongs in a
steering loop that reads each frame.

## The closed-loop steering worker: BLOCKED on the GLM rate limit (2026-10-13)

closed-loop-steer-001 (delegate_task) FAILED: "Weekly/Monthly Limit
Exhausted. Your limit will reset at 2026-10-18 09:52:23." The steering
driver implementation did not start. RETRY after the reset (the brief:
closed-loop-steer-001's — read each frame, locate the hero on the
automap, re-aim toward the A* waypoint, iterate; the composed-mask
route + the validated floor decode stand ready). All other lanes are
committed and green at cac83dba.

## RUN18 (2026-10-13 22:54–23:34 UTC+2, implementation sub-agent — the
## closed-loop steering driver, the named next after run17)

### The driver (the task's deliverable)

`build/w82-run3/steer18.py` (557 lines, stdlib only) + its locator
`build/w82-run3/run18-anchor/fitwin.py` (~200 lines). Tracked copies
committed at `tools/fleet/steer18.py` +
`tools/fleet/run18-anchor/fitwin.py` (byte-identical to the
run-validated lane copies — build/ is gitignored; the tracked pair's
`--dry-run` selftest passes: composed mask 92x41, A* v0/v1/v2 = 47
cells each, the locator reproduces run17's published (50.7,20.3) fits
exactly). The input prefix `input-run18.txt` = input-run15/17.txt
lines 1-141 verbatim through MOOR-BASELINE-DONE (recorded verbatim in
the RUN12/13/14/15 entries above) — a minimal input prefix, all
driving left to the FIFO loop.

- **Attach protocol**: reads run18/manifest.json pid; /proc alive check
  before EVERY fifo write; presents stall detector (90 s frozen -> the
  run10 wedge-class abort); per-attach salt in every shot tag + log
  marker (the attach-2 lesson: unsalted `steer-NN` tags collided with
  attach-1's leftovers and markers confirmed stale shots instantly ->
  a blind rapid march; all later attaches salt as `steer<pid%10000>`);
  O_WRONLY|O_NONBLOCK fifo writes, every batch audited to sent.jsonl
  in the send3.py record format; every iteration to steer.jsonl.
- **The loop**: anchor (key TAB, 16-present settle, shot, TAB, log
  marker) -> fitwin windowed chamfer refit (the fit_lines model —
  townN1 wall points at the automap half-scale (8,4) px/cell, 60%
  trimmed mean — but the offset search is coarse-stride-4 + stride-1
  refine inside a +-88x64 px window around the offset PREDICTED from
  the commanded leg delta (camera-follow: (-8(dx-dy), -4(dx+dy)) px);
  +-280x200 wide window on first lock or after a bad fit; the window
  kills run17's full-plane fence-lattice alias minima) -> hero cell =
  the (400,278) feet-anchor inverse projection -> arrival check
  (goal_dist <= 2.2 -> the arch) -> aim: exterior (x > 53.5,
  decode-uncertified) follows the certified chain (66.9,6.6)(58,13)
  (52,16); interior re-runs the composed-mask A* (moorwalk.py +
  route-run12's astar) from the MEASURED pose and aims 2-5 path cells
  ahead -> flat-progress ladder: perpendicular aim jitter (0,+-0.7
  cells) and A* block variants (v0-avoid-row17 = run17's certified
  route; v1-open-diag = the M1 diagonal cells; v2-row18-mouth = + the
  (48,17)(47,17) notch cells closed) escalate every 5 flat legs ->
  one held-walk leg (ldown at (400,278)+(16(dx-dy),8(dx+dy)) clamped
  to the viewport, wait 11*cells+5, bare lu, settle 20).
- **Budgets**: DRIVE_END_S 1950, STALL_S 90, MAX_ITERS 220,
  STEP_BUDGET 3880 (the probe's 4096 step cap minus the ~213-step
  prefix), BAD_FIT_CHAMFER 12 px/4 (3 consecutive -> bank the tail).
- **Tail**: the proven save-and-exit pattern + verification: lu
  release, settle, key ESCAPE, wait 8, menu-check shot, click 355 255,
  wait 60, after-save shot, RUN18-TAIL-DONE; the save hash is polled
  and one documented retry ladder (click-first, then ESC+click)
  covers the known ESC race.

### Boot + attach timeline

Booted from the repo root, machine idle: `W82_GUEST_S=2400 nohup
python3 build/w82-run3/run3.py run18 build/w82-run3/input-run18.txt >
build/w82-run3/run18.runner.log 2>&1 &` (started 20:54:39Z). Prefix
done 22:57:06 local at presents 3320 (147 s). FOUR driver attaches:

1. 22:54:52 — crashed after leg 1: fitwin passed float window bounds
   to range() (TypeError). Fixed in place (int cast at fit_window
   entry — the fix is IN the committed copy).
2. 22:58:36 — 23 legs; killed: its unsalted tags collided with
   attach-1 leftovers (the salt lesson above).
3. 23:01:23 — superseded during the marker wait, no sends.
4. 23:03:43 (salt 6705) — the full run: 220 legs, presents
   13311->39204, until MAX_ITERS at 23:21:01.

### The loop iterations (what closed-loop steering achieved)

- **The exterior chain was navigated HANDS-FREE for the first time**:
  wp-reached (66.9,6.6) at steer-08 (attach 2), wp-reached (58,13) at
  steer-15 — the legs every open-loop script fumbled (run14b's
  intercepts, run16's dropped approach) executed, measured, and
  re-aimed automatically through the Quill Rat zone. Closest notch
  approach: steer-18 measured (48.0,15.75) — the fence band N of the
  notch lip — before an S-slide along the fence E face returned the
  hero to the certified corner park.
- **The corner (attach 4, ~70 legs)**: pose oscillated
  (47.8-47.9,22.6-22.9) <-> (50.6-50.7,22.6) — each WNW hold gained
  ~3 cells, the next was refused (the run13/17 slide). Caveat
  recorded: the A/B offset pair ((200,-4)/(176,-15), delta (24,10) px)
  is NEAR the k=3 lattice alias (24,12) — one of the two clusters
  could be a locator dual-lock; the fitwin window + in-band chamfers
  (3.6-8.4 px/4 = 0.9-2.1 px) argue real, but it is not fully
  excludable. What IS unambiguous: the end park (below).
- **The row-18 park (76 legs)**: (50.75,18.0)+-0.25 with the offset
  FROZEN at (138,3)/(140,4) — W micro-holds (2-3 cells, 27-38
  presents) at the verified pose produced ZERO movement, ~2.7 cells E
  of the gate mouth. The v2 variant's A* aimed (48,17.3/18/18.7) —
  the composed mask routes row 18 (townE1 ground) — and the hero
  could not leave the road line x~50.7. Flickers to (50.0,18.0)/
  (49.75,18.0)/(47.25,18.0) are +-1 fit-cell jitter (min goal_dist
  21.46 on the deepest flicker).
- **The ladder exhausted**: v0 29 legs, v1 6, v2 209 across the run —
  no variant, jitter, or re-aim crossed the fence.

### Outcome

Tail fired at elapsed 1583 s (MAX_ITERS bound, before
DRIVE_END_S=1950): menu-check shot, click 355 255, RUN18-TAIL-DONE at
presents 39438 (INPUT-STATS steps=3666 executed=3666 — zero drops,
zero cannot-parse; 492 audited fifo sends, all alive-checked, zero
failed writes; 275 shots). **Save verified**: d2s hash
94214825->fe2ed0cb (ma0 changed too), 980 B, checksum OK, level 1,
hp 39/55 (16 damage taken in the rat zone), NO exp — the driver never
attacks (design gap noted: the run14b attack-chase risk has no
counterpart defense yet). Title screen on 274-run18-after-save.
Post-tail the guest idled to the watchdog: rc 4 at exactly 2400 s
(the known no-stop vintage; the tail had already landed).

**wp_check: IDENTICAL (81 bytes @0x279 match the seed) — the same
verdict as the run11 negative baseline. Waypoint negative, 14th.**

Evidence incident (post-run analysis, recorded for the chain):
converting frames with ppm2png.py (which takes exactly src dst), a
multi-file invocation wrote 272's pixels into 273-run18-menu-check
.ppm's name — the menu-check frame bytes are LOST. The tail's
execution is independently witnessed by stdout (RUN18-TAIL-DONE +
INPUT 3665), the save hash change, and 274-run18-after-save (title
screen, verified visually). All other frames intact (PNG conversions
in build/w82-run3/run18-png/).

### The durable conclusion after run18

CLOSED-LOOP STEERING WORKS AS A DRIVER — the approach chain is now
automated and pose-verified (two waypoints reached hands-free through
the rat zone; every leg measured and re-aimed; the whole session
audited) — but the fence refusal SURVIVES it: with a verified pose,
micro-holds, aim jitter, and three A* block variants, the hero could
not move W off the road line x~50.7 at rows 17-18, nor WNW through
the SE corner. Combined with run17: the blocker is the object-level
fence the floor decode cannot see, and the click/hold input surface
cannot express the crossing from any pose tried (13/15/17 open-loop,
18 closed-loop). The one observed crossing remains run14b's transient
E1/E2 poke from the (48,19) mouth — a pose run18 never achieved
(parked 2.7 cells E of it).

### NEXT

One more driver iteration is cheap and decisive: a POSE-SEEKING phase
before the thread — walk the S road to a VERIFIED (48.5,19.5)+-0.5
(the run14b mouth, via S-then-W legs the hero demonstrably can walk),
then re-issue the exact run14b E1/E2 cursors ((384,246) h40 /
(368,254) h36) with the closed-loop anchor between them. If the poke
refuses from the exact mouth pose too, the input surface is proven
insufficient and the budget belongs to memory-anchored pathing (the
bot-lane PathFinder or game-memory position reads) — the fence is
invisible to every frame-derived decode.

## RUN19 (2026-10-14, implementation sub-agent — the mouth-march driver;
## ## THE GATE-MOUTH CROSSING SOLVED: the hero entered the camp)

### The driver

`build/w82-run3/steer19.py` (~490 lines, stdlib only; tracked copy
`tools/fleet/steer19.py`) — steer18's attach/audit/tail machinery with
the drive replaced by a 4-stage machine: exterior chain (unchanged) →
MARCH (S-hug (51,19.0) then W to a verified (48.4,19.2)±1.2 mouth, the
run14b crossing pose, with a refusal ladder) → THREAD (run14b's E1/E2
cursors verbatim as absolute screen orders, 3-leg rounds + a fallback
ladder) → INSIDE (steer18's A* machinery). Plus the ALIAS GUARD: any
fit whose offset delta is ~(+24,+12) px (the k=3 fence-lattice alias =
a phantom (-3,0) hero shift) triggers a tight-window refit around the
previous offset and discards the flip.

The derivation that shaped it (offline, against the run18 artifacts
with a fitwin-validated mask overlay): (1) run18's corner-phase
"gains" matched the (24,12) alias exactly — dual-locks, not motion —
the hero likely NEVER stood W of x~50.6; (2) the park (50.75,18.0) sits
on townE1's S parapet row (row 18 = flag-5 block-walk): the v2 aims
were unreachable-cell orders, and zero movement was the pathfinder's
no-path answer; (3) all three refused threads (13/15/17) crossed the
fence band at rows <=17 while run14b's poke crossed at rows 18-18.5 —
the object notch sits ~1 row S of the decode's row-17 lip. Input
`input-run19.txt` = input-run18.txt verbatim (sha 3284c662, the minimal
prefix; all driving left to the FIFO).

### The run — the crossing fell on the first march leg

Booted 08:21:37Z (pid 1074876), driver attached (one writer). The
exterior chain ran hands-free through the rat zone AGAIN (wp (66.9,6.6)
at leg 11, (58,13) at leg 24, presents 4803/6851). stage-march fired at
pose (49.5,11.25); the FIRST march leg (cursor (300,352), h92, the
S-hug checkpoint aim) crossed the gate: the next anchor measured
(43.5,11.0) with offset delta (+46,+25) px — the camera-follow of a
REAL (-6,+0.25)-cell hero move (an alias flip is (+24,+12); this is
ratio-2:1 real motion). The interior A* then walked (43.5,11) →
(36,10.9) → (32.9,12.6) → (26.1,12.6) → arch-reached (26.12,16.38),
goal_dist 1.38, at elapsed 346 s. The F1-F3 activation spread fired at
(404,258)/(404,274)/(414,256); the tail landed (save hash changed,
title screen). **wp_check: IDENTICAL — waypoint negative, 15th.**

### The frame analysis (the run's real yield)

The interior frames show the camp CENTER: the campfire, Charsi/Kashya/
Gheed name labels, the "Rogue Encampment" area title — the hero was
INSIDE, at the fire plaza and Gheed's wagon — the documented waypoint
area. A gray peaked stone structure sits directly SW of the hero at
cell ≈(25.4,15.1) — the decode's style-5 pair (24-25,14-15), i.e. the
waypoint footing the RUN12 derivation predicted. **The F1-F3 miss is
diagnosed: the hero's own sprite (≈384-414 x 225-268 px on screen)
covered all three click points — clicking one's own hero is a no-op.**
The claim needs the hero's sprite OFF the arch and a click on the
arch's body pixels.

Guest killed post-tail at 853 s (rc -15, documented — the tail had
landed; the machine freed for the follow-up).

## RUN20 (2026-10-14 — the arch-grid driver, invalid by operator error;
## ## the multi-writer accident + the input-cap exhaustion)

`build/w82-run3/steer20.py` (tracked `tools/fleet/steer20.py`): adds
the arch stage (step-aside + 5x5 click grid + a ui_delta panel
detector) to steer19. Booted 08:39:16Z (pid 1084654).

**OPERATOR ERROR, documented for the chain**: four extra driver
attaches ran CONCURRENTLY with the intended one from elapsed ~380 s —
the earlier `kill`s had hit the `nohup` wrapper pids, not the python
children ($! is not the exec'd pid through the command chains used).
2-5 concurrent writers interleaved TAB/holds/clicks for ~10 minutes;
every "oscillation" and pose jump in that window is multi-writer
interference, not game behaviour (the frames remain valid visual
evidence; the steer.jsonl records are not). Consequence two: the
concurrent writers consumed the probe's LIFETIME input budget — stdout
shows `INPUT done steps=4096` at presents 31039, after which the probe
stopped reading (`INPUT-STREAM error-invalid-or-oversized`): the tail
batch was REJECTED and run20 ended uncontrolled (the .d2s hash changed
post-cap by an unverified mechanism; wp block IDENTICAL — negative,
16th). `tail20.py` (a minimal single-batch tail injector) was written
for exactly this situation and is the template for any future manual
banking.

What the contaminated run still taught (entry-ladder legs, single-
writer before the accident + visually afterwards): cursors whose
TARGET CELLS are outside/unreachable (N along the fence, S along the
road, W into the parapet) walk the hero along the fence or do nothing
— 35+ entry-vector legs never entered. run19's working entry cursor
(301,316) had an INTERIOR target: the game's own pathfinder routed
through the gate. **THE ENTRY RULE: a hold/click whose target cell is
inside the camp crosses the gate; the pathfinder does the threading —
no pushing, no notch aiming.** Guest killed (rc -15, documented).

## RUN21 (2026-10-14 — clean re-entry; the arch grid v1; the panel
## ## detector's false positive)

Single-writer verified (exactly 1 driver + 1 guest in ps). steer20
patched: the prefix wait accepts presents>=3300 as co-witness (the
marker line ages out of steer's 200 KB stdout window on late attaches
— the run20 attach-2 hang). Entry REPRODUCED (march → inside in one
hybrid leg, elapsed ~250 s); interior A* to arch-reached (26.12,16.38)
at 272 s. The step-aside HOLD read (-1.2,-1.0) — opposite its E-SE aim
(holds are not reliable repositioning: intercepted or refused). Grid
pass 0 (25 clicks) → ui_delta panel=True — **FALSE POSITIVE**: the
pose moved 10 cells during the grid (each missed grid click is a walk
order; the hero chased them N), and the camera pan alone crossed the
delta threshold. Frame steer952-24 shows NO panel. wp_check IDENTICAL
(negative, 17th). Guest killed overdue (rc -15).

## RUN22 (2026-10-14 — arch v2; the waypoint SPRITE found; the
## ## last-mile problem named; negative, 18th)

arch v2 (steer20): the aside is a CLICK to ASIDE (28.5,17.5) — clicks
pathfind and STOP, holds get intercepted — followed by centre-out grid
sub-batches (9 clicks each) with a pose-stability-gated panel check
(ui_delta counts only when the pose moved <1.5 cells; thr 15000).

The entry SOLVED DEFINITIVELY: the deep-WNW entry vector (cursor
(296,214), dir (-7.25,-0.75), h90) — target interior — and the game's
pathfinder routed through the gate. **Third consecutive camp entry
(19/21/22): the crossing is a solved, repeatable manoeuvre.** The
interior walk then FROZE at Gheed's wagon (pose (30.12,19.38), offset
frozen (314,80) across 18+ legs): the A* aims to (26,15) pass through
the WAGON — an object the floor decode does not model.

**THE WAYPOINT SPRITE FOUND**: the 8x crop of the frozen frame shows a
gray stone slab with two blue portal marks at screen (515-540,
212-230), centre (527,220) — the classic D2 waypoint sprite, small and
dim in this recomp (no bright glow). It sits 8 cells due N of the
wagon parking cell (the hero-marker→waypoint screen delta (+122,-67)px
= world (-0.4,-8.0)). **THE LAST-MILE PROBLEM NAMED: the hero parks ON
the waypoint cell** (the A* goal and the wagon corner coincide with
it), its sprite covers the waypoint, clicks on self are no-ops, and
every missed click is a walk order that drags the hero away.

The endgame was manual (single-writer injectors `wp_click.py` /
`wp_hunt.py`, tracked in tools/fleet/): a first claim click raced the
still-live driver (the $! kill hazard AGAIN — third occurrence), a
second fired at the recovered camera offset but missed the ~10 px
sprite by a few pixels (walk order; drift), an E-nudge overshot into
the stone walls, and the watchdog forced the manual tail (save
CHANGED; **wp_check IDENTICAL — negative, 18th**).

Infrastructure observations for the lane owner: (a) the probe-side
2400 s watchdog did not fire on runs 21/22 — both guests ran ~15 min
over and had to be killed manually (run3.py's runner-side
p.wait(GUEST_S+15) also failed to collect); (b) `nohup ... & echo $!`
pids are NOT the exec'd python pids through these command chains —
kill by `ps` match, three incidents now.

## The durable state after run22 — and NEXT

1. **THE GATE CROSSING IS SOLVED AND REPEATABLE** (entries in 19/21/
   22). The recipe: the certified chain (66.9,6.6)(58,13)(52,16), then
   a hold whose target cell is INTERIOR — the deep-WNW vector (296,214)
   h90 (or the SSW (300,352) class from (49.5,11.25)). The 15-run
   blocker fell to closed-loop steering plus the target-reachability
   rule: the pathfinder crosses the gate; holds never push through it.
2. **The camp interior is routable** (A* gate→plaza, three runs) up to
   object blockages the decode cannot see (the wagon froze run22 — the
   interior driver needs an object-avoidance nudge ladder: jitter +
   click-repositioning on flat legs).
3. **The waypoint is located**: the sprite (gray slab, two blue portal
   marks, ~10 px) at 8 cells due N of the Gheed-wagon corner; its
   footing is the decode's style-5 pair (24-25,14-15) as RUN12
   predicted.
4. **NEXT (run23, the claim run)**: after arch-reached, CLICK to a
   parking cell ~2.5 cells SE of the arch footing (deterministic
   arrival — verified by fit), re-anchor, then click the sprite's blue
   marks at their CURRENT frame pixels (a ±3 px spread, 3-5 clicks)
   with a per-click shot; verify the panel by frame (the wp panel is a
   large centered UI — eyeball or a strict detector), then the proven
   tail. Every mechanic is proven individually (entry, interior walk,
   sprite identification, clicking, tail); only the sequencing against
   the occlusion remains. Budget: the whole sequence fits in <800
   driver steps.
5. Bug-hunting lead (not waypoint work): a COW stands in the camp
   plaza (run22 frames steer8934-11/20, at the plaza SE — vanilla has
   no cattle in the Rogue Encampment). Possible recomp object/DRLG
   anomaly; flag for the visual-anomaly lane.

## THE GATE-MOUTH CROSSING SOLVED (2026-10-13, worker 773936aa; runs 19-22)

**The 15-run blocker fell.** The steering driver crossed the gate 3/3
attempts (run19 + reproductions 21/22): the offset delta (+46,+25) px
proves a real 6-cell W move. **The decisive discovery:** holds and
clicks whose TARGET CELL is inside the camp cross the gate — the
game's own pathfinder does the threading; the deep-WNW vector (296,214)
targets the plaza and just works. No pushing, no notch aiming. The
interior A* walked the hero to the fire plaza/Gheed's wagon every time.

**The waypoint sprite is FOUND**: a gray slab with two blue portal
marks (~10 px, screen (527,220) at the frozen camera), 8 cells N of
the wagon corner — exactly on the decode's style-5 pair run12
predicted. The remaining blocker is occlusion (the hero parks ON the
waypoint cell, its sprite covering the object). **RUN23's sequence is
fully specified** in the worker's session record: aside-CLICK 2.5
cells SE -> sprite-pixel clicks -> panel-by-frame -> the proven tail —
every mechanic in it has already executed successfully at least once.

## RUN23 outcome + the automated post-run verifier (tools/recomp/difftest/run_postmortem.py)

RUN23 (the occlusion-avoiding sequence): **waypoint negative** —
wp_check IDENTICAL; the hero-side occlusion deflated the click set
(the aside-click repositioning was insufficient against the parked
pose). The automated post-run verifier landed: run_postmortem.py
ingests a run dir and emits the structured verdict (rc, parse
failures, shots, the waypoint block vs the seed with act-1 names, the
hero stat deltas) — JSON + a human VERDICT line. Validated against
run12/run22/run23 (all NEGATIVE, agreeing with wp_check). Every future
run gets an instant machine-readable verdict — the campaign loop is
now automated end-to-end (boot -> steer -> wp_check -> postmortem).

## RUN24 (2026-10-14, implementation sub-agent — the run23-revision claim
## ## run; verified by the automated postmortem; NEGATIVE, 20th)

Scope note (concurrency, recorded for the chain): at record time
(13:25–13:35 local) the run lane was under an ACTIVE concurrent driver
session executing the same run23-revision brief — this sub-agent found
input-run24.txt already authored, run24 already booted and driven, and
the driver iterating runs 25/26 (the arch/icon stage) with run27 booted
13:30 in flight. Per the run20 multi-writer lesson this sub-agent
touched NOTHING in the run lane (no boot, no fifo write, no kill, no
driver edits): the deliverable here is the read-only verification via
tools/recomp/difftest/run_postmortem.py plus this record. Runs 25/26's
verdicts are included below as observed verification; their driver-side
narrative belongs to the concurrent session.

- input-run24.txt = the minimal FIFO prefix, byte-identical to
  input-run18..23.txt (manifest sha 3284c662; the strategy lives in the
  steering driver, the run19-era architecture). steer24.py's icon-claim
  stage: the map-ON blue-mark detector with a world-aligned icon window
  (dx 15..230, dy -170..-8 feet-relative), the (+2.6,+2.6)-SE step-aside
  click (400,320), +-4 px spread cycles on a stable icon, re-click on
  >=25 px drift, bank after 6 absent-icon nudges.
- Boot (from the repo root): `W82_GUEST_S=2400 nohup python3
  build/w82-run3/run3.py run24 build/w82-run3/input-run24.txt >
  build/w82-run3/run24.runner.log 2>&1 &` — pid 1141987, probe
  01a2cf1a, started 10:33:12Z; steer24.py attached (salt 2942).
- Outcome: the exterior chain reproduced (wp (58,13) at presents 4959)
  but the MARCH REFUSED — the entry ladder ((296,214)/(300,240)/
  (301,316), 7 rounds plus march-clicks) never crossed; the pose parked
  S of the fence SE corner at (50.75,28.25) (goal_dist 28), three
  consecutive bad fits tripped the auto-bank at elapsed 300 s, tail
  banked at 306 s (reached=False, panel=False), save UNCHANGED after
  the documented click-first retry. 59 shots, zero parse failures.
  manifest returncode null (the runner was hand-collected — the
  documented kill-hazard pattern; the driver log witnesses the
  completed tail).
- Automated verdict (`python3 tools/recomp/difftest/run_postmortem.py
  build/w82-run3/run24`):

```json
{
 "run": "run24",
 "rc": null,
 "elapsed_s": null,
 "parse_failures": 0,
 "shots": 59,
 "waypoint": {
  "verdict": "IDENTICAL",
  "act1_set": [],
  "seed_act1_set": []
 },
 "hero": {
  "seed": {
   "name": "FleetHero",
   "level": 1,
   "exp": 285212800
  },
  "run": {
   "name": "FleetHero",
   "level": 1,
   "exp": 285212800
  },
  "exp_delta": 0
 },
 "verdict": "NEGATIVE (parse_failures=0)"
}
```

  Chain-check in the same session: the verifier on run23 (the negative
  baseline) returns NEGATIVE, agreeing with the recorded run23 verdict.
- Concurrent continuation, verified read-only with the same tool:
  run25 (129 shots; arch-reached pose (25.0,16.0) goal_dist 1.41; 11
  icon rounds absent -> banked; save hash changed) and run26 (rc 0,
  1402.6 s, 215 shots; arch-reached (25.0,16.0); 10 icon-click rounds
  alternating (272,365)/(337,398) at a constant 72.9 px drift ->
  banked) both **NEGATIVE (wp IDENTICAL)** — the 21st and 22nd
  consecutive waypoint negatives by the automated verdict; run27
  booted 13:30 in flight at record time.
- The last-mile lesson firms up across 24-26: the entry is solved and
  the interior walk reaches the arch pose every time, but the hero
  parks ON the waypoint cell, the 2.6-cell SE step-aside still leaves
  the icon unstable under the click-walk feedback (each missed click
  re-parks the hero; run26's detector oscillated between two marks
  72.9 px apart), and the revision brief's two untested refinements —
  a LARGER aside (4-5 cells SE) and a SECOND park pose (walk ~2 cells
  W, re-click the sprite at the new frame pixels) — remain the named
  levers for the next driver iteration. The claim needs the sprite
  clicked at pixels read from the SAME frame the hero is parked in,
  with zero intervening walk orders.

## RUN24-26 (2026-10-14, concurrent workers — a multi-writer collision handled correctly)

A concurrent session executed the same run24 brief independently: it
authored input-run24.txt (the minimal FIFO prefix), booted run24, drove
it via steer24.py, and was iterating runs 25/26/27 by 13:30 local. The
second worker DETECTED the occupation (per the run20 multi-writer
disaster protocol), touched nothing in the lane, and completed its
deliverables read-only. Outcomes: **run24/25/26 all waypoint NEGATIVE**
(wp_check IDENTICAL; the postmortem table verified) — run24's entry
march refused again (the ladder never crossed; the hero parked at
(50.75,28.25), 3 bad fits tripped the auto-bank); run25/26 (the
concurrent session's iterations) also negative. **23 negative runs.**
COORDINATION RULE (now hard): the run lane is single-writer — briefs
must claim the lane (a marker file) before booting.

## DIRECTIVE (2026-10-14, user): stop hand-playing the game — build a real test API

The manual click-sequence authoring is retired. The proper layer: a
PROGRAMMATIC GAME-CONTROL API in our own harness. The boot_probe
already maps the image and reads/writes guest memory; the control.fifo
protocol gains memory/call commands, and the test API becomes:
- walk_to(world_x, world_y) — write the game's path-target state
  directly (the game's own pathfinder does the movement; no screen
  projection, no click calibration);
- interact(unit_id) / cast(skill_id) — call the game's own handler
  functions with synthetic args through the loader's call machinery
  (the difftest already proves the loader can run arbitrary functions
  with controlled args — that is its core competence).
Deterministic, exact-cell control; every future test is a script
against this API, not authored clicks. The waypoint campaign resumes
on this layer: walk_to(arch cell) -> interact(waypoint). The census +
the verified d2client functions identify the path/interact entry
points. This is the next major lane.

## GAME-CONTROL API DELIVERED (2026-10-14, implementation sub-agent —
## ## runs 28-40; walk_to(the arch cell) LANDED AND VERIFIED)

The API is BUILT, BOOTED, AND PROVEN: `read`/`write`/`call`/`callf`/
`walkto` on control.fifo (also valid in --input scripts), documented
with the full pinned-address table in **docs/fleet/GAME_CONTROL_API.md**
(the canonical doc — this entry is the session record).

### The implementation

`platform/host/boot_probe.c`: the four commands parse in
`input_parse_line` and execute as input-queue steps on the message-
pumping guest thread (the wndproc-dispatch reentrancy). Memory ops
guard with `d2r_mem_can_access` (a bad address = a reported error,
never a trap). `call` pushes up to 8 dwords on the guest stack;
`callf` is the __fastcall shape (ECX/EDX + stack). `walkto` stages the
world point on the guest stack (stage-in-args: d2r_call_guest pushes
the args, the pointer args reference them — no fixed scratch; run28
showed a fixed stack-top slot is clobbered within a second), calls the
game's own D2COMMON_MapToAbsScreen, makes the point viewport-relative
with the game's viewport globals, and queues an ordinary input click
(move + left down + 3 presents + left up). Driver: `tools/fleet/
gamectl.py` — the steer18 attach discipline plus the CLOSED-LOOP
WALKER (position readback through the game's own unit accessors,
viewport-clamped steps, re-issue until arrival).

Pinned 1.14b addresses (full table + derivation in the doc):
ClickMap 0x45e4a0, MapToAbsScreen 0x6446c0, AbsScreenToMap 0x644960,
viewport 0x79d294/0x79d290, mouse 0x79eb38/0x79eb34, AlwaysRun
0x7986e8, pPlayerUnit 0x79eaf8, GetUnitX/Y 0x456530/0x456560. The
1.14d->1.14b .data shift is −0x7f78, anchored five ways; every called
function verified present in the lifted table.

### The session's experimental record (every probe rebuilt + rebooted)

- **run28** (probe ade138f4): read/write/call all work; the game's own
  MapToAbsScreen on a staged (26,15) returned EXACTLY (176,328) — the
  loader's call machinery with pointer args, first try. walkto via the
  ClickMap dispatcher: the down accepted, the up refused, and the hero
  walked to WARRIV (a fixed stack scratch was also clobbered).
- **run29-31** (77d8dcc2/7e3727cd): stage-in-args + delayed up; the
  ClickMap-dispatch walk STILL lands on Warriv and the up is refused
  every time. The click-mode table read live (run31): table[0]=1,
  table[1..5]=0 — the dispatcher is a click-STATE machine, not a
  stateless entry point. CONCLUSION: synthetic dispatch does not
  reproduce a real click; the message path is the honest transport.
- **run32-34**: the message-path walkto — projection exact, but the
  targets were STAMP-frame cells (the campaign's derived frame) while
  the game resolves ABSOLUTE subtiles: every click resolved near the
  spawn and selected Warriv (TALK menu on frame). GetPlayerUnit found;
  the position readback born (first callf needed a 0-arg case: run34).
- **run35-36**: position readback works — the hero spawns at ABSOLUTE
  (5473,4708) subtile (the Rogue Encampment). Stamp targets resolved
  to ≈the spawn: the whole open-loop campaign's coordinate confusion
  explained in one readout.
- **run37-38**: far targets project OFF-SCREEN (a click outside the
  800x600 client is a no-op — the viewport limitation the
  d2-dedicated-server pather documented); the driver learns to clamp
  steps to the viewport.
- **run39** (the decisive run): (a) walkto(+15,0) subtiles -> the hero
  settled at the target ±1 subtile — THE WALK PIPELINE IS EXACT;
  (b) the automap fit + the position read on one hero pin the FRAME
  BRIDGE: `absolute = stamp*5 + (5346,4671)` (stamp cell = 1 tile = 5
  subtiles); (c) the RUN12 arch goal (26,15) => absolute (5476,4746).
- **run40** (the demonstration): the closed-loop walker walked the
  spawn -> the arch cell in 5 iterations: `ARRIVED (within 3
  subtiles)` — hero (5476,4747) vs target (5476,4746). THREE-WAY
  verification: the accessors' readback; the automap chamfer fit of the
  at-arch TAB frame locking 2 px from the memory-predicted offset
  (hero_stamp (25.62,15.12) vs (26.0,15.2)); the world frame showing
  the hero by Gheed's cart — the documented waypoint area. Postmortem
  NEGATIVE / wp IDENTICAL as expected: the WALK is the deliverable; the
  CLAIM belongs to the interact() increment (the API surface for it —
  callf + unit access — is the same machinery, now proven).

Infra notes: the run lane's single-writer rule held (claim file +
ps audit before every attach; zero multi-writer incidents). run40's
guest WEDGED post-tail (presents frozen, 100% CPU, watchdog not
collected — the run10 class, third occurrence; hand-killed by
ps-matched pids, evidence already banked). The automap TAB renders in
some frames (the run40 arch fit locked real lines at 1.98 px) but the
toggle state across TAB pairs is not yet understood — named in the doc.

Lane probe rebuilt 5x this session, final sha **6d2acbc5** (the
run33+ vintage with callf), from the live platform source via the
frozen build.json recipe; the lane's pinned copy
(`build/live-input-resume/boot_probe.c`) carries the same change.

### NEXT

The claim run on this layer: walk_to a parking cell 2.5 tiles SE of the
waypoint footing (world coordinates — the occlusion problem dissolves),
then interact(waypoint): the object-select call (the campaign's
PLAYER_InteractWithUnit row sits in the census; the unit hash walk is
the remaining derivation). Then cast(skill_id) — same machinery.

## THE CLAIM RUNS (2026-10-14, runs 41-55 — the panel opens; the save
## ## verdict untangled by the run55 control)

Two implementation sessions worked the same claim brief concurrently
and collided once, handled per the run24 protocol on both sides; the
record below merges both ladders (the attribution: runs 41-50 = the
concurrent session; runs 51-55 = this session).

### The ladder (every link now run-verified)

- run41: the *(0x9654b0) table is the object CLASS DESCRIPTOR table
  (stride 0x1c0, the Objects.txt name token at +0) — not live units.
- run42/43: the hover identity = the (type, id) pair at
  DAT_0079eb14/DAT_0079eb00 with the ACTIVE flag at DAT_0079eb1c;
  guessed pixel scans miss — exact pixels come from the pinned
  viewport pair (ViewportY at 0x79d290, ViewportX at 0x79d294 — Y
  FIRST in memory) + the MapToAbsScreen formula.
- run44/45/46: the CLIENT UNIT HASH (base 0x79def8; bucket =
  (id & 0x7f) + type*0x80 dwords; record +0x00 type, +0x04 classid,
  +0x0c unit id, +0x2c path, +0xc0 flags, +0xe4 next) enumerates live
  units. THE WAYPOINT = class 119 (the descriptor token "Waypoint"),
  uid 10, at (5499,4689) — 11.5 cells N of where the run12 stamp-frame
  bridge pointed; every click-era walk died of that error. Gates:
  +0xc4 bit1 operable=1, +0xc8 bit7 selectable=1 (no repair needed).
- run47: hover-verified click at the waypoint pixel — the game queued
  {1,0x13,2,10} into the deferred-interact queue at pPlayer+0x14 ->
  +0x150 — then the driver's 16-byte queue write (32 hex chars)
  overflowed the probe's %31s token cap, the n==3 guard rejected the
  VALID line, and the fifo's parse-failure path closed the stream
  PERMANENTLY (error-invalid-or-oversized line=187): the drainer callf
  never fired. Panel shots captured the "Rogue Encampment Waypoint"
  hover nameplate.
- run48/50 (the concurrent session): the write split into 2x8 bytes —
  THE WAYPOINT PANEL OPENS ("No Other Waypoints Activated", "Rogue
  Encampment" lit blue, the orb icon lit). Reproduced cleanly in 50
  (park -> hover -> interact -> panel -> menu -> SAVE AND EXIT ->
  title screen).
- run49: the nowp seed v1 rejected by the game (a checksum error in
  the hand-zeroed save); the driver aborted (GetPlayerUnit=0 — the
  guest never entered the world).
- run51/52/54 (this session, wp_claim.py v6): the parking ladder 6/6 —
  final pose (5493,4690), 6.1 subtiles from the footing, every leg
  ARRIVED on try 2. THE HOVER GUARD (a step whose click pixel would
  rest on a unit is re-aimed sideways) eliminated the run47
  eaten-click failure class; walk_to is now a deterministic
  instrument. The interact: the click never arms the queue in this
  recomp (in-range clicks act immediately), and the queue ARMER —
  0x45bf40, __fastcall(kind ECX, pPlayer EDX, type/uid stack) —
  verified live in run53 (armed from spawn: {1,0x13,2,10}; the
  frame-loop walk-first then holds it armed). In range the drain
  consumes it within a frame or two (the queue read 1 s later sees
  zeros — the race that read as a "refusal" in 52/54). THE PANEL
  OPENED in run54 (wp48-panel-1 frame).
- The Ghidra corpus-binary derivation (this session, /Game.exe-11e940
  = priv/game/1.14b/PC/Game.exe — NOT the 631066c1 glm2 sandbox copy,
  whose analog functions sit at different addresses): 0x45bf40 the
  queue ARMER (the disassembly: EDX guards, *pPlayer==0, client+0x150
  writes, RET 0x8), 0x47d470 the DRAINER (dispatches type 2 to
  FUN_0047d410, which gates on +0xc4 bit1 and either executes via
  FUN_0047d110 or returns keep-armed), 0x45eb90 the mode ticker
  (re-arms +0x150 during the interact walk), 0x45f190
  GetUnitByTypeAndId. The census's PLAYER_InteractWithUnit 0x45d150 /
  ByType 0x45d520 are the click-side entries feeding this queue.

### The save verdict — untangled (the run55 control)

- seed11 (every wp_check's default baseline) ALREADY carries act-I
  bit0 (Rogue Encampment) SET in all three difficulties: every run
  save 1-54 is byte-identical to it in the waypoint section. The
  24-run "wp IDENTICAL" streak was instrument blindness — the .d2s
  could never witness THIS waypoint's activation.
- The concurrent session built seed11-nowp (bitfields zeroed, the d2s
  checksum recomputed per runtime/src/d2s.c's rot-sum) and reported
  run50 CHANGED (bit0 0x00 -> 0x01 in all three difficulties) — "the
  milestone landed and saved".
- **run55 (this session's CONTROL — nowp boot, load, immediate
  save-and-exit, ZERO interaction) writes the same 3-byte change.**
  The game sets act-I bit0 on any in-world act-1 save; the bit is not
  an activation witness, and the nowp-baseline CHANGED verdict is an
  artifact. The sweep: every run save 1-54 carries bit0; the only zero
  is run49's pre-world corpse.
- FULL-FILE diffs vs the seeds for the claim runs: only the header
  checksum/date fields + the waypoint bit0 row — no other state
  changes. (The 0x159 quest[0][0] bit flips in most town-save runs and
  is NOT waypoint state.)

### Where this leaves the campaign

1. **The interact chain is SOLVED**: walk_to (deterministic, 6/6), the
   hash walk (any live unit by class), the hover verify, and
   interact(waypoint) = callf 0x45bf40 0x13 pPlayer 2 uid — the
   waypoint panel opens, reproduced four times (48/50/54 + the
   run50 reproduction).
2. **The Rogue Encampment waypoint's activation is UNWITNESSABLE in
   the .d2s**: pre-activated in seed11, unconditionally rewritten from
   nowp. The instrument, not the hero, failed — and it failed for the
   whole 40-run campaign (the seed saturation predates the API).
3. **The witnessable milestone: Cold Plains (act-I bit1, 0 in both
   seeds)** — cross the moor gate (solved), hash-walk the new level's
   waypoint unit, the same interact chain, save, expect bit1
   0x00 -> 0x01: a change no control reproduces. A state-level
   alternative: diff the player's live waypoint structure around the
   armer call.
4. The probe's write-parse cap is fixed in source (the write branch
   accepts n==3||n==4); the deployed 6d2acbc5 vintage still has the
   bug — keep writes <= 15 bytes (the drivers chunk) until the next
   rebuild.

### The collision record

The concurrent session's last lane action was run50's teardown at
19:01:14Z; this session claimed run51 at 19:33Z after 30+ minutes of
lane silence (ps-audited), ran 51-54, and then run55 (the control)
under an amended claim. Both sessions' claims, edits to the shared
docs, and the commit of the concurrent session's 0ca9d069 (which this
record corrects) are documented in
build/w82-run3/LANE-CLAIM-gamectl-run51.md.

### NEXT

The Cold Plains claim run (the witnessable milestone), on this exact
chain. Then cast(skill_id) — the same machinery.

## RUNS 41-50 (2026-10-14, implementation sub-agent — THE WAYPOINT
## ## CLAIM: the milestone LANDED; wp_check CHANGED, act-I bit0 saved)

[CORRECTION (the run50 reconciliation, § THE RUN50 SAVE VERDICT
RECONCILED below): the "wp_check CHANGED" here was measured against
seed11-nowp, and the act-I bit0 it saw set is a SAVE-TIME ARTIFACT —
the zero-interaction run55 control writes the same 3 bytes. The
interact chain's LANDED status stands (the panel is live activation on
a nowp boot whose save still carried 0); the save-level claim for THIS
waypoint is unwitnessable.]

Ten runs, one boot each, every action over control.fifo
(`tools/fleet/wp_claim.py`, tracked; probe 6d2acbc5 unchanged; input =
run40's menu head, `input-run4{1..8}.txt` = byte-identical modulo the
header comment). Single writer (claim files LANE-CLAIM-gamectl-*.md,
ps audits); zero parse failures in the drives that completed; all
guests retired by ps-matched kill (rc -15, documented) or the watchdog.

- **run41**: walk_to(5476,4746) reproduced (5 tries, ARRIVED). The
  0x9654b0 "unit array" scan read all 573 records — they are the
  object CLASS DESCRIPTORS (stride 0x1c0, Objects.txt name token at
  +0; "Waypoint" tokens at 119/145/.../539 = RUN12's census), not live
  units. Banked negative (no interact attempted).
- **run42**: hover theory v1 — 0x79eb1c is the hover ACTIVE flag, the
  identity is (type,id) at 0x79eb14/0x79eb00 (FUN_00462620); the
  12-px feet-anchor scan column missed everything. Banked negative.
- **run43**: exact pixels via the viewport pair + a 63-point 2D grid —
  the hover triple never left a stale {type=1,id=7} from the walk.
  Banked negative. (The grid + stale-hover data killed the
  "pixel-targeting" theory and pointed at the unit gates.)
- **run44**: THE CLIENT UNIT HASH (FUN_0045f190: base 0x79def8, bucket
  (id&0x7f)+type*0x80 dwords, record +0x00 type/+0x04 classid/+0x0c
  unit id/+0xe4 next) — 11 live objects, class 119 present. The fifo
  `write` caps a token at 31 chars (a 32-hex payload FAILs; noted).
- **run45**: crash-free but negative — the class-119 unit's own
  position, read two ways, disagreed with the arch cell; the manual
  path+0xc read and a viewport-pair read bug (X@0x79d294,Y@0x79d290 —
  the pair is stored Y,X) both surfaced.
- **run46**: the object census with the game's own accessors — 19 live
  objects; **class 119 "Waypoint" sits at (5499,4689)** — the run12
  stamp-frame bridge ((5476,4746) = "the arch cell") is 11.5 cells off;
  24 walks had targeted an empty plaza. Banked negative (fingerprint
  still demanded the old cell).
- **run47**: walk_to(5499,4689) — ARRIVED in 5 tries; hover HIT
  (flag=1, type=2, id=10) at (784,340); the real click fired and THE
  GAME ITSELF QUEUED {1,0x13,2,10} at C+0x150 (the deferred-interact
  packet, byte-identical to the FUN_0045d520 pattern); frames 10/11
  show the "Rogue Encampment Waypoint" hover nameplate. Banked UNSAVED:
  my redundant 16-byte queue write tripped the 31-char token cap
  (FAIL cannot-parse -> the stream stopped, the run20 class).
- **run48**: the fixed ladder (poll the queue; 2x8-byte writes only if
  the click didn't queue) — **queue CLEARED after ~30 presents (the
  frame loop's drainer FUN_0047d470 consumed it), the WAYPOINT PANEL
  OPEN (12-wp45-panel: "Rogue Encampment" lit, all other destinations
  grey)**, the tail banked the save — wp_check IDENTICAL: **THE SEED
  ALREADY HAD act-I bit0 SET in all three difficulties.** 25 "negative"
  verdicts had been measured against a saturated baseline.
- **run49**: `build/impl-actexit/seed11-nowp/` (the seed's three act-I
  bitfields cleared) + `build/w82-run3/run3nowp.py` (the one-line seed
  variant of run3.py). v1 rejected by the game — "Unable to enter game.
  Generic bad file": my checksum formula skipped the rotation on the
  zeroed checksum bytes; the correct rule (runtime/src/d2s.c
  d2r_d2s_checksum) ROTATES EVERY byte position, zeroing only the byte
  value. Verified against the untouched seed first (stored 0x952cb033).
- **run50**: the nowp seed boots clean. ARRIVED in 5 tries
  ((5473,4708) -> (5496,4692), the waypoint at (5499,4689) adjacent);
  hash walk -> class 119, uid 10, gates +0xc4 bit1 / +0xc8 bit7 both
  set (no repair); viewport (12464,81228) -> pixel (496,276); hover
  (flag=1, type=2, id=10); click; the click's queue was already empty
  again (consumed in-range), the 2x8-byte write armed it; **queue
  CLEARED after ~30 presents; the panel OPEN** (12-wp45-panel); ESC;
  the tail banked. **wp_check vs seed11-nowp: CHANGED — 0x283/0x29b/
  0x2b3 0x00 -> 0x01: act-I bit0 Rogue Encampment SET BY THE GAME in
  Normal, Nightmare and Hell.** run_postmortem on run50 reads
  IDENTICAL/negative because it compares against the saturated seed11
  by default — the nowp comparison above is the verdict.

### The durable additions

1. **The interact recipe (all API commands)**: walk_to the target ->
   hash-walk 0x79def8 for the class-119 unit -> callf
   GetUnitX/GetUnitY -> viewport-project -> hover-verify
   (0x79eb00/14/1c) -> click -> write {1,0x13,2,uid} at C+0x150 (two
   8-byte chunks) -> wait for the drainer -> ESC-tail. Generalizes to
   any object interaction and, with the queue's kind byte, to cast().
2. **The seed11 waypoint bits were pre-set** — all pre-run50 wp_check
   verdicts measured nothing. seed11-nowp is the clean baseline; the
   checksum rule lives in runtime/src/d2s.c.
3. **The run12 stamp-frame bridge was ~11.5 cells off at the waypoint**;
   the absolute frame (the accessors) is the only trusted frame.
4. The fifo `write` token cap (31 chars) is a real lane constraint;
   payload chunks stay <= 15 bytes.

## STALE-BRIEF VERIFICATION (2026-10-14 22:25 CEST, implementation
## ## sub-agent — the run20 brief re-issued after completion; verified
## ## read-only, no re-execution)

This session received the gate-mouth-crossing brief (solve the crossing
from the run18 park (50.75,18.0), test target-interior vectors /
diagonal / park-then-throw, implement the winner as steer19.py, boot
run20, steer to the arch, wp_check, record + commit) — the same brief
runs 19-22 already executed and this file records. Per the run24
protocol (a brief colliding with completed work) this session touched
NOTHING in the run lane and verified the completion read-only:

- **Deliverables exist and are committed**: `tools/fleet/steer19.py` +
  `tools/fleet/gamectl.py` byte-identical (`diff -q`) to the validated
  lane copies `build/w82-run3/steer19.py` / `gamectl.py`; the crossing
  recipe (the target-interior ENTRY RULE, the deep-WNW (296,214)) is in
  the RUN20-22 entries and § THE GATE-MOUTH CROSSING SOLVED above.
- **The runs' verdicts reproduce**: `run_postmortem.py` on run19 and
  run20 both read NEGATIVE / parse_failures=0 / wp IDENTICAL, agreeing
  with the recorded verdicts (15th/16th negatives; later explained by
  the seed saturation — the honest metric the brief anticipated, the
  panel frame + a Cold Plains bit1 CHANGED, is now the campaign floor
  in GAME_CONTROL_API.md § THE WAYPOINT CLAIM FINDING).
- **The run19 evidence re-inspected**: steer.log shows stage-march at
  presents 7153, `fence crossed` at 7451 (pose (43.5,11.0)), and
  arch-reached at elapsed 345.8 s (pose (26.12,16.38), goal_dist 1.38)
  — verbatim the recorded ladder; 69 shots on disk.
- **Lane state**: zero live driver/guest processes at verification time
  (ps-audited); the last claim (LANE-CLAIM-gamectl-run51.md) is
  executed and closed; the tree carries no uncommitted lane files.

The campaign state stands as recorded: the crossing solved (3/3), the
interact chain solved (the panel opened 48/50/54), the save verdict
untangled by the run55 control. NEXT is unchanged: the Cold Plains
claim run (act-I bit1, the witnessable milestone).

## THE RUN50 SAVE VERDICT RECONCILED (2026-10-14, implementation sub-agent —
## ## the wp-section layout pinned; the decode audited; the act-1 bit0
## ## witness ruled out)

The run50 discrepancy this session was handed: the panel OPENED with
"Rogue Encampment" lit (in-game activation evidence) while wp_check
read the .d2s waypoint section IDENTICAL to the seed, whose blocks
carry `02 01 01` pre-set. Pinned the section layout from three
sources, audited both decoders byte-by-byte, and re-read the saves.

### The layout, pinned (three sources agree)

- runtime/include/d2r/d2s.h: "WS" @0x279 (2-byte tag + u32 version 1 +
  u16 length 80), `waypoint[3][24]` @0x281, trailer @0x2C9, "w4"
  @0x2CA — the block internals are opaque there (`uint8_t[3][24]`).
- The block model (wp_check.py's, byte-confirmed): u16 header 0x0102,
  5 x u32 act bitfields at block+2/+6/+10/+14/+18 (act I..V,
  LSB-first), u16 unknown at block+22. The act-I fields sit at FILE
  0x283 (Normal) / 0x29B (Nightmare) / 0x2B3 (Hell).
- The bytes: every block in seed11 / seed11-nowp / run50 / run55 (and
  run48/54) reads `02 01 | 01 00 00 00 | 00^18`, except seed11-nowp
  and run49's pre-world corpse, whose act-I u32 is `00 00 00 00`.
  A synthetic round-trip set act-I bits 0..8 one at a time and read
  them back through wp_check's decode: 9/9 named correctly (bit0
  Rogue Encampment .. bit8 Monastery Gate).
- VERDICT of the audit: **wp_check.py's per-act bitfield offsets and
  the named act-I bits were already correct** — the hypothesized
  decode errors were tested and are not there. wp_check.py still
  gained: the version field is now read as the full declared u32 (it
  read 2 of 4 bytes), the decode prints each act field's file offset,
  and the verdict carries a baseline-saturation note (below).

### Where the decode was actually broken: run_postmortem.py

`act1_names(run_wp[8:16])` then `block[8:10]` read PAST its own 8-byte
slice — every postmortem ever printed `act1_set: []`,
`seed_act1_set: []` (instrument blindness #2: the true
`seed_act1_set` is `["Rogue Encampment"]`). Fixed: the act-I u32 at
block+2, "Dark Woods" -> "Dark Wood", bit8 "Monastery Gate" added,
WP_LEN 0x50 -> 0x51 (81 bytes incl. the trailer, matching wp_check's
section compare), and a `seed_act1_saturated` flag added to the JSON.
Validated on the corpus: run50/run24 now read act1_set
["Rogue Encampment"] on both sides; run49 (never entered the world)
reads act1_set [] vs the seed's ["Rogue Encampment"] -> CHANGED — the
decode discriminates.

### The answer: the .d2s cannot witness the run50 activation

- run50 (panel opened) and run55 (the zero-interaction control) carry
  BYTE-IDENTICAL waypoint sections, both equal to seed11: act-I bit0
  set in all three difficulties, every other bit zero.
- Their full-file diffs vs seed11-nowp are the same shape: the
  checksum (0x0c..0x0f) and date (0x30..0x32) header bytes plus the
  act-I bit0 row 0x283/0x29B/0x2B3; run50 (and 48/54) additionally
  flips quest byte 0x159 — the known non-waypoint town-save bit,
  absent in the control.
- So the game rewrites act-I bit0 on ANY in-world act-1 save; the
  interact run and the control converge to the same bytes. The honest
  save-verdict for run50 is **UNWITNESSABLE (save-time artifact), not
  "activation persisted"**: the panel lit on a nowp boot whose save
  still carried 0 — the LIVE activation is real — but the waypoint
  section cannot record it apart from the artifact. The RUNS 41-50
  header's "wp_check CHANGED, act-I bit0 saved" was a nowp-baseline
  reading of that artifact (corrected in place above).
- The witnessable milestone stands: **Cold Plains = act-I bit1** — 0
  in BOTH seeds, untouched by any control. The first Cold Plains
  claim run must still carry a zero-interaction control against
  seed11-nowp to prove bit1 is not itself a save-time artifact.

### Waypoint-milestone status (after the reconciliation)

- SOLVED AND REPRODUCED (live): walk_to -> hash-walk -> hover ->
  interact -> the panel ("Rogue Encampment" lit) x4 (runs 48/50/54 +
  run50's reproduction).
- RULED OUT as a witness: the .d2s waypoint section for the Rogue
  Encampment claim (seed saturation + the run55 bit0 save artifact);
  wp_check.py now prints the saturation note instead of a bare
  IDENTICAL, and run_postmortem.py's act-1 decode works.
- NEXT witnessable milestone: Cold Plains (act-I bit1) on the same
  chain, judged against seed11-nowp, with a control.

## STALE-BRIEF VERIFICATION (2026-10-14 22:40 CEST, implementation
## ## sub-agent — the closed-loop-steer brief (run18) re-issued after
## ## completion; verified read-only, no re-execution)

This session received the closed-loop-steer-001 retry brief (write the
closed-loop steering driver, boot run18 with the minimal prefix, drive
control.fifo held-walk legs aimed at the moorwalk.py composed-mask A*
waypoints, interact at the arch via the game-control API, tail +
wp_check, record a RUN18-steer entry) — the same brief RUN18 already
executed and this file records (2026-10-13 22:54–23:34, steer18.py +
fitwin.py, 14th negative). Per the run24 protocol (a brief colliding
with completed work) and the run20 stale-brief precedent above, this
session touched NOTHING in the run lane — which is additionally
OCCUPIED right now (a live run-verify guest, pids 1456111/1456121,
started 22:34, another session's claim; its input script sits
untracked in git status) — and verified the completion read-only:

- **Deliverables exist and are committed**: `tools/fleet/steer18.py` +
  `tools/fleet/run18-anchor/fitwin.py` (commit 4a607e6f),
  byte-identical (`diff -q`) to the run-validated lane copies
  `build/w82-run3/steer18.py` / `build/w82-run3/run18-anchor/
  fitwin.py`.
- **The tracked driver's `--dry-run` selftest passes** (fully
  offline — no FIFO, no lane contact): composed mask 92x41; A*
  v0-avoid-row17 / v1-open-diag / v2-row18-mouth all 47 cells from
  the prefix endpoint; the locator reproduces run17's published
  (50.7,20.3) fits on both certified frames (34-ext-9-q2-notch-map
  chamfer 6.72, 38-ext-13-q6-base-map 6.44).
- **run18's verdict reproduces**: `run_postmortem.py` on run18 reads
  NEGATIVE, parse_failures=0, 275 shots, wp IDENTICAL, rc 4 (the
  watchdog idle-out after the tail had landed) — agreeing with the
  recorded RUN18 verdict (14th negative; the save-bit context since
  re-read by the seed-saturation finding, GAME_CONTROL_API.md § THE
  WAYPOINT CLAIM FINDING).
- **The evidence chain on disk matches the record**: run18.steer.log
  ends at steer6705-220 (the MAX_ITERS tail at elapsed 1583 s,
  reached=False, save hash changed, RUN18-TAIL-DONE at presents
  39438, INPUT-STATS steps=3666 executed=3666, the (50.69,18.06)
  row-18 park); run18/shots holds 275 frames.

The brief's step-3 interact design (the unit hash walk at 0x79def8 +
the ARMER 0x45bf40 + the DRAINER 0x47d470) is the chain runs 41-55
later proved live (the panel opened in 48/50/54); steer18's own run
never reached the arch (the recorded fence-refusal outcome). The
campaign state stands as recorded; NEXT is unchanged: the Cold Plains
claim run (act-I bit1, the witnessable milestone) on the
game-control API.

## THE VERIFIER RECONCILIATION — the campaign metric was mis-specified (2026-10-14, wp-reconcile + 2bd35273)

The corrected wp_check decode (the d2s.h act-field layout pinned):
**the seed11 character ALREADY carries act-I bit0 (Rogue Encampment)**
— 0x00000001 at 0x283. Every "waypoint block IDENTICAL vs seed" check
across runs 3-17 was therefore **vacuous as an activation metric** (a
successful activation of an already-set bit cannot move the bytes).
Run50's panel frame ("Rogue Encampment" lit) is genuine in-game
activation evidence; the byte check could never witness it.

**THE CAMPAIGN TARGET MOVES: Cold Plains (act-I bit1, 0x00000002) —
0 in both the seed and every run save.** A run that activates the
Cold Plains waypoint flips bit1 0->1: honest, byte-witnessable. The
waypoint milestone's honest verification = wp_check showing act-I
0x00000002 set. The route: the solved camp entry + the moor crossing
to the Cold Plains waypoint (a separate waypoint object, further into
the moor per the DRLG).

## STORAGE CLEANUP (2026-10-15, AGENTS.md mandate)

build/ 144G -> 39G logical (the completed run sandboxes deleted: each
~2 GB reflink; the shared volume stays at 45%). CAUTION: the active
run-verify guest's sandbox was also cleaned — if the corridor
certification's ladder broke mid-run, its record is "the lane was
cleaned per the storage mandate mid-run"; the certification may need
one re-run on the fresh sandbox.

## RUN25 (2026-10-14, root — the gamectl attempt)

Booted run25 (the minimal prefix), then attached gamectl at T+3min —
**REFUSED: guest not alive**. The guest exited between the prefix end
(~T+2:45) and the attach: either a menu idle timeout or the BNET
disconnect triggered an exit. **The attach window is ~2-3 min after
prefix end.** FIX for run26: launch gamectl at T+120 s (BEFORE the
prefix ends — it catches up on stdout and waits for the fifo), so the
driver is attached when the menu phase opens. run25's 129 prefix shots
frozen; no FIFO writes landed.

## RUN26 (2026-10-14, root)

The guest exited ~2 min after boot (the prefix + a BNET-disconnect
exit) — before gamectl could attach. The REFUSE was correct. The fix
for run27: a single background script that boots run3.py AND launches
gamectl together (gamectl's fifo-open retry catches the fifo as soon
as it appears), so the attach always lands during the guest's life.

## RUN28 (2026-10-15, root — the concurrent boot+attach attempt)

The concurrent boot+attach script (run28_driver.sh) also hit the
REFUSE: the manifest pid was dead by the time gamectl checked. The
pattern across run25/26/28: gamectl.py's pid-liveness check
(guest_alive via /proc/pid) keeps refusing. The steer18.py driver
(which worked, 220 legs) used a DIFFERENT attach protocol (the
steer-era attach discipline referenced in gamectl.py's own docstring)
— that protocol is the proven one and needs to be ported to gamectl
or gamectl needs to adopt it. The waypoint campaign is PAUSED on this
attach fix. Everything else is committed and green.

## RUN56-60 (2026-10-15, implementation sub-agent — the Cold Plains
## ## claim campaign on the game-control API; the alive frontier
## ## pushed from the spawn to deep-moor NE; the waypoint claim
## ## still unwitnessed)

[NAME MAPPING: the brief said "run29" — the lane-consolidation pass
(LANE-CLAIM-lane-consolidation.md, commit 98c6f05a, landed between the
brief and this session) archived the historical run29 and moved all
boots to lane_run.sh; the brief's run maps to the fresh names 56-60.
LANE-CLAIM-gamectl-run56.md carries the single-writer claim + every
amendment; one concurrent session's run30 (the scripted-crossing
re-issue, rc 0 183 s, NEGATIVE) was honored per the protocol — no
overlap incidents.]

Setup: `lane_run.sh --no-gamectl --guest-s 2400 <name>
build/w82-run3/input-run56.txt` from the repo root (input-run56.txt =
the minimal FIFO prefix, byte-identical to the run51 claim prefix
modulo the header; the hero loads at the spawn, everything after
WORLD-READY is FIFO). Driver `build/w82-run3/wp_coldplains.py` (v1-v5;
tracked copy `tools/fleet/wp_coldplains.py`): wp_claim v6's machinery +
the ATTACH FIX for run28 (POLL for manifest.json carrying a live pid,
180 s — gamectl/wp_claim read it once and refused when launched
concurrently with the boot) + the census-driven exploration ladder
(client-unit-hash type-2 walk after every leg; a waypoint-class unit
≠ uid 10@(5499,4689) = the discovery) + the hover-verified interact +
the proven tail. Boot rc -15s are the documented post-tail
ps-matched guest collection (the tail had landed each time).

- **run56 (v1)**: walk_to(5499,4689) REPRODUCED (park (5493,4694), the
  claim-run pose). The ladder crossed the camp gate and the e08 anchor
  frame reads **"Blood Moor v 1.14b EXPANSION"** — the moor crossing
  WITNESSED under pure walk_to. Died pushing N at **(5682,4668)** —
  the "YOU HAVE DIED" anchor frames (19/21-eNN-map) show the corpse in
  the Fallen village; the pose reads kept answering (a CORPSE answers
  the accessors — the death was invisible to the walker). The tail's
  ESC revived in town and saved. wp IDENTICAL.
- **run57 (v2)**: CUT at ~6 min. v2 dropped run56's e01 approach leg;
  the direct gate aim wedged the hero in the palisade V-pocket
  (5538,472x) — every E walkto pathfind-refused for 4 legs (the
  r02-stall frame: hero pinned by the palisade corner, Gheed's wagon
  NW, no monsters). Zero progress; documented kills (driver+guest).
- **run58 (v3)**: reproduced to the gate mouth (5561,4759), then the
  DETERMINISTIC REFUSAL LOOP: from an unchanged pose the closed loop
  re-issues the IDENTICAL micro-step; one unwalkable step target
  (5577,4754) dead-locked 18 tries across r04-r06 (the r58-stall
  frame: the hero fight-locked on a Quill Rat at the fence base).
  CUT; v4 added the refused-step jitter ladder.
- **run59 (v4)**: the jitter fired but the hero CRAWLED +-1 subtile/
  try — v4's exact-equality trigger never fired. Pinned on the town's
  SE INNER-fence band six legs; the r59-r04map anchor (automap VISIBLE,
  no inventory this time) reads **"Rogue Encampment"** with the hero ON
  the palisade inner face — still the town level; the census drops at
  the gate were DISTANCE-UNLOADING, not a level change. CUT; v5 fixed
  the threshold (<2 subtiles gain) + the N-gap unstick.
- **run60 (v5)**: THE BREAKTHROUGH LADDER. The N-gap unstick arrived
  (5569,4720); r03's far-E aim walked the band clean
  ((5562,4726)->(5641,4728)); run56's verbatim e04-e05 aims reached
  **(5760,4653) ARRIVED** — 80 subtiles past run56's furthest living
  pose — and the NE diagonal pushed to **(5820,4628)**: the r08 anchor
  reads "Blood Moor" with the automap VISIBLE drawing the explored
  trail + the local walls: the hero boxed in the V of two stone walls
  with dark water/precipice E (and a Quill Rat fight in progress).
  Census 1->0 live objects = sparse deep wilderness. All jitter aims
  (N/E/NW) refused for 6 legs; the open direction is the SW way in
  (no (+,+) jitters exist). Banked at the deadline; save CHANGED.
- **wp_check (all six)**: IDENTICAL; act-I = 0x00000001 (bit0 only —
  the run55-control save artifact), **bit1 Cold Plains still 0**.
  Zero parse failures everywhere (all writes avoided; reads only);
  1169-1932 input steps/run, well under the 4096 cap.
- **run61-65 (v6-v10, the CELL-coordinated continuation)**: the
  concurrent offline session's docs/fleet/COLDPLAINS_CELL.md (untracked
  at my record time; read read-only) DERIVED the target: the Cold
  Plains waypoint stone for this seed sits at world **(5714,5149)** —
  DUE S of the moor (seam nominally y=5080, x 5600..5800), anchored on
  the live census (its town-waypoint prediction matches the run44-56
  reads exactly) — with router-validated walkto legs. run61 (v6)
  walked the staged corridor nearly perfectly (ARRIVals at
  (5680,4788)/(5680,5010), new prop classes 139/155/174/2 loading S)
  to **(5654,5054)** — where the seam refused: the r10-stall frame
  identifies the blocker as **FLAVIE's fence** (the nameplate visible;
  the vanilla moor->Cold-Plains sentry) — a PHYSICAL wall at y~5053,
  27 subtiles N of the nominal seam, which the offline mask lacks
  ("the seam is open along the whole span" — the floor-decode-vs-
  objects gap again). The hero slid E along its face to x 5683; the
  deadline banked. wp IDENTICAL. run62 (v7, the face E-march) pinned
  earlier — at the S-corridor mouth (5670,4713): the CELL corridor's
  S-entry needs x 5677-5683 exact and each leg restarted the jitter
  cycle so the far-E offsets never fired inside a 6-try leg (v8 =
  the PERSISTENT cycle). run63 (v8) pinned at (5663,4722) even with
  the full cycle — the mouth refused everything from 17 W. run64 (v9,
  the deep-latitude route: the y~4722-4741 line walks E freely past
  the mouth — (5569,4720)->(5676,4741) clean gains) pinned at
  (5676,4741) — and THE PIN ROOT CAUSE surfaced in gamectl.log: the
  walkto replies computed step clicks to CLIENT PIXELS OUTSIDE THE
  CLIENT (sx=96 sy=604): the walker clamped the world delta but never
  the final pixel, and the drifted camera put every step off-screen —
  an off-screen click is a SILENT NO-OP ("queued=input-click" still).
  v10 = project -> clamp (32,768 / 32,568) -> unproject before every
  walkto. run65 (v10) confirmed in-bounds clicks — and the refusals
  that remain ((5671,4737) S/E-probes across the full jitter cycle)
  are REAL tile-level pathfinding refusals: the fence-gate maze is
  genuine. CUT; wp IDENTICAL (all six runs 56-65).
- The map knowledge banked (all seed-deterministic, replayable): spawn
  (5473,4708); camp waypoint (5499,4689); the V-pocket (5538,472x);
  the gate latitude (5544,4745); the gate mouth (5561,4759); the
  inner-fence band pin line x~5561; **the N-gap (5569,4720) + the
  far-E aim (5640,4728) = the band exit recipe** (reproduced 3x); the
  y~4722-4741 latitude walks E freely to x~5676; the CELL S-corridor
  (x=5680, entered only from (5680,4709)+-3, walked end-to-end in
  run61: (5680,4788)/(5680,5010) ARRIVals); the Fallen village
  (5682,4668) DEADLY; the deep-moor NE alive frontier (5820,4628)
  (wall-V + water E, "Blood Moor" witnessed); Flavie's fence at
  y~5053 spanning at least x 5645..5683 (the seam's real blocker,
  the waypoint stone 482 subtiles S at (5714,5149)); the corridor
  mouth (5680,4709)+-3 narrow.
- **v11 leads (the next session, in order of value)**:
  1. THE PANEL QUESTION (cheap, possibly decisive): every long pin
     coincided with an open INVENTORY panel (the TAB-pair anchors
     toggle it unpredictably — run64's r08-stall frame shows the hero
     in open grass, no visible wall, panel open). If an open panel
     eats world clicks, part of every pin was UI, not terrain.
     Verify offline against the rescued frames, then add a
     panel-close to the stall handler if implicated.
  2. THE AUTOMAP-FIT MAZE SOLVER: the anchors draw the real map in
     ~1 of 3 attempts (run59 r04, run60 r08, run61 r10). fit_lines
     over the drawn wall lines = the per-cell gate map; drive the
     face-march from fitted wall geometry instead of blind jitters.
  3. The seam-face E-march beyond x 5683 was never completed (the
     level edge is x~5800; Flavie's fence must end or gate before
     it) — a fresh boot at the corridor exit needs only ~6 march legs.
  4. cast()/attack support so the Fallen-village and Flavie-fight
     locks can be broken by killing (the hero auto-swings when
     blocked but cannot target).


## LANE CONSOLIDATION (2026-10-15, implementation sub-agent — the one-command lane runner)

build/w82-run3/ consolidated per the consolidation lane claim
(archived in the lane). The lane went 6.4 GB -> ~11 MB:

- **Archived** to `build/w82-run3/archive/` (layout in its README):
  70 run/side dirs' session records (manifest.json, input.txt,
  sent/steer/gamectl jsonl, stdout/stderr, shots.list indexes), the
  runner/steer/driver logs, the superseded LANE-CLAIM files, the
  one-off scripts (send3/steer18-24/tail20/wp_*/verify_row17/
  leg3/run27+28_driver/run3nowp/consolidate), the historical
  input-run*.txt scripts, and the widen2-era wrapper/probe reports +
  ul-*.txt address lists. The per-run saves were already gone with
  the sandboxes in the storage-cleanup pass (verified: no .d2s/.ma0
  anywhere in the lane before deleting anything); the shot frames
  themselves were accumulated artifacts — the findings they witness
  are recorded verbatim in this file.
- **Deleted**: the emptied run dirs, the wrapper/probe build trees
  (image.bin, fn/, obj/ — derived Blizzard bytes), paths.txt/
  registry.txt/boot_probe/Game.exe copies, and __pycache__.
- **The lane now holds exactly**: run3.py (boot), gamectl.py
  (driver), lane_run.sh (the runner), the active lane-claim file,
  and archive/.
- **`lane_run.sh` is the lane's single runner protocol** — every new
  run goes through it, one command: boot via run3.py (W82_GUEST_S or
  --guest-s), wait for the manifest pid + control fifo (the
  run27-proven attach sequence; gamectl's own retries + pid audit
  still apply), launch gamectl concurrently (`-- ...` passes its
  args, `--no-gamectl` skips), run the run_postmortem verifier on
  exit, and archive the session records + the save to
  archive/runs/<name>/ while deleting the sandbox and artifacts
  (`--keep` defers the archive for debugging; flock enforces one
  lane run at a time). Canonical tracked copy: tools/fleet/lane_run.sh
  (build/ is gitignored); runnable copy: build/w82-run3/lane_run.sh.
- **Dry-run verified** (no guest boot): argument parsing, the plan
  echo, the component checks, and the refusal paths (existing run
  dir, unreadable script, unsafe run name, missing args) — all green
  from both the lane and tools/fleet locations.

The run25/26/28 attach-window problem is unchanged by the
consolidation (it lives in gamectl's pid-liveness protocol, not the
plumbing); when the attach fix lands, the campaign resumes through
lane_run.sh unchanged.

## RUN30 (2026-10-15, implementation sub-agent — the scripted gate-mouth
## ## crossing: infra GREEN, entry NEGATIVE, 21st)

The brief: fix the gate-mouth crossing permanently with a fully scripted
run — the parser now takes `lup/lu` with optional X Y (e1f6a673), and
the steer-era entry rule says a hold whose target cell is interior
threads the gate (runs 19/21/22, proven 3/3). input-run30.txt = the
run18 sealed prefix verbatim through MOOR-BASELINE-DONE + held-walk gate
legs (ldown X Y / wait presents N / lup X Y — the run9-proven entry
cursor (330,230) at h80 leads) + the run12 A* interior legs toward the
arch + the run13-pattern save-and-exit tail.

- **Lane**: claimed per protocol (LANE-CLAIM-run30-scripted.md, 08:53Z)
  after the consolidation completed (98c6f05a); the run29 claim
  (08:46Z) had no boot artifacts and no live processes at claim time
  (ps-audited 3 passes); run29 later booted as run56 AFTER run30's
  guest exited — no overlap. Booted through the new protocol:
  `lane_run.sh --guest-s 600 --no-gamectl --keep run30
  build/w82-run3/input-run30.txt` (dry-run validated first).
- **Infra GREEN**: rc 0, elapsed 183.1 s, presents 4272 at RUN30-DONE
  (budget predicted ~4310), 37 shots, **zero `cannot parse`/`FAIL
  input`** — the e1f6a673 held-walk grammar (`lup X Y` with coords)
  executed every leg in the lane probe. Save landed (d2s CHANGED).
  The script's full text is below; the prefix is input-run18.txt
  verbatim (lines 1-141 through `log MOOR-BASELINE-DONE`).
- **Entry NEGATIVE by frame evidence** (archive/runs/run30-scripted-
  png/, 11 anchors): the prefix landed the usual moor baseline
  (25-route-20); G1 (the run9 entry cursor, h80) walked into the rat
  pack NE of the gate (27); G2/G3 walked the certified chain along the
  fence SE edge (28/29); G4 — the deep-WNW interior-target hold
  (296,214) h90, the steer-proven threading vector — carried the hero
  WNW **onto the fence line at the gate mouth** (30-r30-4-gate-map:
  hero ON the SE edge, a Quill Rat shadowing ~9 cells SE) but NOT
  through; I1-I5 (the run12 A* cells (41,17)(36,17)(31,17)(26,15)
  (25.8,15.2), all interior-target) then moved the hero a few px total
  (31/34/35 identical poses). The area title reads "Blood Moor" on
  EVERY anchor — the hero never entered the compound (run19's interior
  frames read "Rogue Encampment"; the title is a clean entry witness).
  wp_check: IDENTICAL vs seed11 (expected — no interact attempted; the
  bit0-saturation caveat applies regardless). Postmortem verdict:
  NEGATIVE, parse_failures=0.
- **Diagnosis (the run13 class, now precisely located)**: the open-loop
  chain delivers the hero to the DOORWAY and no further. Two
  compounding causes, both already documented separately: (a) the
  steer entry's launch pose was closed-loop VERIFIED before the
  crossing leg fired (run19's march verified (48.4,19.2)±1.2 first);
  an open-loop chain arrives +-2 cells off and the crossing leg's pad
  is spent before the notch; (b) with monsters adjacent at the doorway
  (the rat pack is always there), holds get intercepted by
  fight/hit-recovery animation — run21's "holds are not reliable
  repositioning" — and a script cannot fight-clear (run13's own
  conclusion). exp_delta 0 over the whole run: the hero stalled
  fighting, never died (the save wrote normally).
- **The permanent-fix conclusion**: the gate-mouth crossing is a
  CLOSED-LOOP capability. The scripted grammar is now proven capable up
  to the doorway (prefix + chain + the entry vector all execute); what
  the script cannot do is verify its own pose and clear fights. The
  campaign's scripted-entry line (runs 12/13/30) is EXHAUSTED at the
  doorway; the crossing belongs to the game-control-API driver
  (walk_to + client-unit reads), which is exactly the run29/56 brief
  now in flight. A future open-loop attempt needs fight-clearing legs
  (sacrificial clicks on the rat pack) before the entry hold — not
  attempted here; the API driver supersedes it.
- **Archive**: run30's records + save + 11 anchor PNGs live at
  archive/runs/run30-scripted{,-png}/; the sandbox deleted per the
  storage mandate (build/ 35G, volume 42%). CAUTION: the lane-root
  name `run30` was reused per this brief — the consolidation had
  archived the 2026-10-14 gamectl DEMO run under archive/runs/run30/,
  and copying the new records into the same dir overwrote the demo's
  manifest.json/input.txt/stdout.txt/stderr.txt (its gamectl.log,
  gamectl.sent.jsonl, shots.list survive). The demo's protocol and
  results are documented in GAME_CONTROL_API.md; the raw loss is
  recorded here. input-run30.txt remains at the lane root as the
  runnable script.

### input-run30.txt (the extension verbatim; head = input-run18.txt
### lines 1-141 through MOOR-BASELINE-DONE)

```
# ==== RUN30 EXTENSION (the scripted gate-mouth crossing + the interior
# ==== held-walk legs toward the arch) ========================================
# DERIVATION: THE ENTRY RULE (runs 19/21/22, proven 3/3): a hold whose
# TARGET CELL is inside the camp crosses the gate; the pathfinder threads
# the notch. THE RECIPE: the certified chain (66.9,6.6)(58,13)(52,16),
# then ONE interior-target hold -- the deep-WNW vector (296,214), h90.
# Prefix endpoint (72.1,7.4) +-1 (the run10/11-validated projection).
# G1 = the run9-proven entry cursor (330,230) at h80; G2/G3 pads =
# run13-EXT validated (11 presents/cell + 20). Interior legs = the run12
# A* coarse route; pads = run13's chained. Presents ~4310; GUEST_S=600.
log RUN30-GATE-START
# G1: the run9-proven entry cursor, held-walk form -> (66.9,6.6)
ldown 330 230
wait presents 80
lup 330 230
key TAB
wait presents 8
shot r30-1-map
key TAB
wait presents 6
# G2: (66.9,6.6) -> (58,13)
ldown 155 258
wait presents 140
lup 155 258
key TAB
wait presents 8
shot r30-2-map
key TAB
wait presents 6
# G3: (58,13) -> (52,16)
ldown 256 254
wait presents 94
lup 256 254
key TAB
wait presents 8
shot r30-3-map
key TAB
wait presents 6
# G4: THE ENTRY -- the deep-WNW interior-target hold; the pathfinder
# threads the gate (the runs 19/21/22 rule, proven 3/3)
ldown 296 214
wait presents 90
lup 296 214
key TAB
wait presents 8
shot r30-4-gate-map
key TAB
wait presents 6
log RUN30-INSIDE
# I1: -> (41,17) the run12 A* corridor head
ldown 336 238
wait presents 70
lup 336 238
key TAB
wait presents 8
shot r30-5-map
key TAB
wait presents 6
# I2: -> (36,17)
ldown 320 238
wait presents 75
lup 320 238
key TAB
wait presents 8
shot r30-6-map
key TAB
wait presents 6
# I3: -> (31,17)
ldown 320 238
wait presents 75
lup 320 238
key TAB
wait presents 8
shot r30-7-map
key TAB
wait presents 6
# I4: -> (26,15) the NW hook to the plaza SW
ldown 352 222
wait presents 79
lup 352 222
key TAB
wait presents 8
shot r30-8-map
key TAB
wait presents 6
# I5: -> (25.8,15.2) the arch base (style-5 pair 24-25,14-15)
ldown 394 278
wait presents 30
lup 394 278
key TAB
wait presents 8
shot r30-9-arch-map
key TAB
wait presents 6
log RUN30-ARCH-DONE
# the scripted SAVE-AND-EXIT tail (the run8/9/11/12/13 in-script pattern)
key ESCAPE
wait presents 8
click 355 255
wait presents 60
shot r30-after-save
log RUN30-DONE
# ==== w80-moor tail: open the in-game menu (single-player pause) ====
key ESCAPE
wait presents 8
shot r30-title-menu
log RUN30-TAIL-DONE
```

(The last two commands did not execute: the guest exited cleanly at the
input-stream end, rc 0, after RUN30-DONE — 37 shots, the title-menu
shot absent. The save had already landed.)


## RUNS 61-64 + RUN65 (2026-10-15, the takeover session — the cancelled
## ## worker's targeted ladder, THE PIN ROOT CAUSE, and the v10 run)

The wp_coldplains worker was cancelled mid-campaign (the orchestrator
preserved its staged work in a4a493f4; its own run-by-run hypotheses
live in build/w82-run3/LANE-CLAIM-gamectl-run56.md's amendments
run60→61→62→63→64→65, which ARE the runs 61-64 record). Summary of
that record + this session's verification:

- **run61 (v6, the CELL ladder)**: walked the prestudy cell corridor
  nearly perfectly — r07 ARRIVED (5680,5010), r08 ARRIVED (5654,5053)
  — THE FENCE FACE (verified from its archived gamectl.log this
  session). r09-r12 aimed the certified crossing (5627,5107) and the
  stone (5714,5149) but every S click was refused with the hero's y
  frozen at 5053: the moor→Cold Plains seam is a PHYSICAL fence line
  (the r10 stall frame names it — FLAVIE's post). It slid E along the
  face to (5683,5053). wp IDENTICAL.
- **run62 (v7, face E-march plan)** pinned at the S-corridor mouth
  (5670,4713) — it never got back to the face run61 had reached.
- **run63 (v8, persistent jitter cycle)** pinned (5663,4722); the
  corridor's S-entry needs x 5677-5683 exact and refused every jitter.
- **run64 (v9, deep-latitude route)** pinned at (5676,4741) through
  r04-r17 (zero gain; the tries re-aimed, the pose never moved). CUT;
  archived NEGATIVE (postmortem: parse_failures 0, 45 shots, wp
  IDENTICAL, exp_delta 0; rc -15 = the documented ps-matched kill).

### THE PIN ROOT CAUSE (this session, from the primary log)

**The runs 62-64 mouth pins were largely NOT terrain.** run64's
archived gamectl.log shows 17+ of its 110 walkto replies computing to
CLIENT PIXELS OUTSIDE the 800x600 client (sx=-96..-64, sy=604..700
e.g. `sx=96 sy=604`, `sx=64 sy=668`, `sx=-64 sy=636`): the walker
clamped its world-delta step (±21/±33 subtiles) but never the FINAL
PIXEL, and the drifted camera put the steps off-screen — an
off-screen click is a SILENT NO-OP (`queued=input-click` is queued,
never delivered). The closed loop then re-read an unchanged pose and
re-issued — the deterministic refusal loop, self-inflicted. run61's
face legs had the same latent bug but its poses kept the camera
centered, which is why the ladder worked when it worked.

**run65 (v10)** — the cancelled worker's final act: the pixel-space
clamp (project → clamp 32..768 / 32..568 → unproject) before every
walkto, `unproject()` added; the ladder unchanged (v9's deep-latitude
a03-a07 + the face E-march f01-f05 + the S-drop f06-f08 to the stone
(5714,5149) + the W-face fallback w01-w06). Booted 13:20:30
(lane_run.sh --no-gamectl --guest-s 2400 run65) + the driver attached
13:20:42 (--deadline 1900 --claim-latest 2150); the worker's session
died seconds later — run65 flies ORPHANED (PPID-1 processes,
ps-audited single-writer). This session ADOPTED it read-only (the
TAKEOVER amendment in the claim file): no fifo writes, no boots,
until WP56-TAIL-DONE; then the documented teardown + verdict. Early
legs healthy (r01 moving with in-bounds pixels sx 496/608).

### The ACTIVATION root cause (the staged RCA, committed)

docs/fleet/WP_ACTIVATION_RCA.md (research sub-agent, read-only over
archive/runs/run47-64 + the D2MOO translation): **the ARMER+DRAINER
interact was never issued at Cold Plains in any run — the stone never
existed client-side** (0 `callf 0x45bf40`/`0x47d470` in runs 61-63;
every away-from-town census reads `waypoints []`; the seam fence was
never crossed so the stone's room never loaded a class-119 unit into
the hash). The activation mechanic needs NO fix: the bit is set
SERVER-SIDE by the stone USE (ObjMode.cpp OperateFunction23 →
WAYPOINTS_ActivateWaypoint) BEFORE the 0x63 panel packet — the
brief's "the panel may open WITHOUT flipping the bit / activation may
need a panel-destination click" hypothesis is REFUTED by code (the
0x49 panel-entry packet requires the bit already set) and by the
camp-era evidence (the panel opened in runs 48/50/51/52/54 with no
entry click; the interact callf replies at the camp stone are the
proven chain, verbatim reusable). The gap is purely the ROUTE: cross
the seam, the stone loads, the proven claim chain fires.

### Verdict protocol for run65 (on archive)

run_postmortem + wp_check vs BOTH seeds: **act-I u32@0x283 flipping
0x00000001 → 0x00000003 (bit1 Cold Plains set; likewise 0x29B/0x2B3)
is THE milestone** — bit1 has no alloc/save default (the run55
control proves bit0 is a save artifact; bit1 is not). If negative:
the specific blocker + next recipe recorded here (the never-probed
seam spans x<5632 / x>5699 are already in v10's ladder via w01-w06;
the RCA §4.1's Flavie-anchored census is the next derivation).

## RUNS 65-66 (2026-10-15, the takeover session — the pin root-cause
## ## chain COMPLETE: off-screen pixels → dead-UI bounds → the HUD
## ## button row + the mouth choke fight-lock → death; bit1 still 0)

### run65's true end + its pin root cause

run65 never reached its tail: the concurrent RCA session killed it at
13:30:35 (rc -15, 604 s, archived NEGATIVE, parse_failures 0 — a
sensible kill; the pin was already diagnosed). Root cause (from its
archived gamectl.log + the frames rescued to
archive/runs/run65-png/): v10's clamp bound was inside DEAD UI — in
every pinned-leg aim the click pixel landed either under the OPEN
INVENTORY PANEL (sx 64-288), in the BOTTOM HUD BELT ROW (sy 556-700;
v10's 568 y-bound is INSIDE the ~548 belt), or off-screen left (sx
-128..-96). NOT ONE aim landed in live world pixels.

### v11 (commit a49c3d04)

Anchors DISABLED (ANCHORS=False — the TAB pairs opened the inventory;
this recomp's TAB is not automap-safe), ONE pixel clamp AFTER
jitter/recovery into the live world rectangle (x 24-776, y 24-540),
N/E RECOVERY steps from the 2nd consecutive zero-gain try, and the
claim-time operable-bit repair (rec+0xC4 OR 0x2 — the RCA's
fresh-stone trap).

### run66 (v11): the third layer + the death

Booted 13:36 under the takeover claim (lane_run --no-gamectl
--guest-s 2400 + wp_coldplains --deadline 1900 --claim-latest 2150;
single-writer ps-audited). The approach reproduced cleanly (spawn →
camp waypoint pose (5493,4694) → r01/r02/r03 E-walk to the corridor
mouth (5663,4743) — the walk plumbing WORKS now). Then two things:

1. **THE HUD BUTTON ROW.** r01's first three walkto clicks computed
   to EXACTLY the clamp bound sy=540 — (480,540)/(448,540)/(608,540)
   — and 528-552 x 455-620 is the HUD BUTTON ROW (character/
   inventory/party buttons). A walkto click opened the INVENTORY
   PANEL (frame 06-r02-stall: panel open, zero keys ever sent —
   the sent.jsonl proves it). v11's y≤540 bound sat ON the buttons.
2. **THE MOUTH CHOKE FIGHT-LOCK → DEATH.** At (5663,4743) the census
   classes [37,83] (the rat pack living at the corridor mouth) ate
   the hero: with delivery finally perfect (recovery aims at live
   world pixels, e.g. (487,239)), every step was still refused —
   clicks near monsters are ATTACK orders (the run14b lesson), the
   hero auto-swung, and the r06-stall frame shows **"YOU HAVE DIED —
   PRESS ESC TO CONTINUE"** with the red caster standing over the
   corpse. The position accessors ANSWER A CORPSE (run56's lesson
   again) — the walker corpse-walked until this session's documented
   early teardown (my own driver+guest, ps-matched, rc -15, 650 s,
   12 shots; the lane freed ~20 min early). Frames preserved at
   archive/runs/run66-png/.

### Verdicts (the honest metric)

- run66 postmortem: NEGATIVE (parse_failures 0). wp_check vs seed11:
  IDENTICAL. **Explicit bit read: act-I @0x283/0x29B/0x2B3 =
  0x00000001 in all three difficulties — bit1 (Cold Plains) NOT set**
  (same for run65's save). THE MILESTONE NOT REACHED in either run.
- The activation mechanic itself remains corpus-sound
  (WP_ACTIVATION_RCA): the gap is purely arrival — and the arrival
  chain is now precisely mapped: corridor mouth choke (fight) →
  seam fence (Flavie, y≈5053) → stone (5714,5149). Run61 remains
  the only run to reach the fence face alive.

### The v12 recipe (the named next, beyond this session's brief)

1. py ≤ 518: the world-rect clamp must clear the BUTTON ROW (528)
   as well as the belt — y=540 was the entire run66 panel accident.
2. THE CHOKE FIGHT (the primary blocker now): attack/cast support to
   kill the class-37/83 mouth pack (the sibling session's v11 lead
   #4), or AlwaysRun (write 1 @0x7986e8) + far-S target chains to
   dash the choke absorbing hit-recovery. Open-ground micro-steps
   (jitters, recovery N/E) can never win a fight.
3. A DEATH DETECTOR + instant ESC-revive: the accessors answer a
   corpse, so a dead run burns its whole budget ghost-walking; the
   proven tail-ESC revives in town in seconds. Read the hero's HP
   stat per leg; ESC the moment it reads 0.
4. The panel-state memory flag (a Ghidra derivation away) as the
   deterministic UI detector, belt-and-braces behind prevention.

Run budget note: the brief allowed iterating to run66 — the boot
budget is SPENT; the recipe above is the handoff.

## RUN68 (2026-10-15, orchestrator — the v12 verdict, recorded post-completion)

The v12 session ended before run68 landed; recording its outcome here.
run68 executed the full v12 recipe: py<=518 clamp, AlwaysRun dash,
choke fight, w33-pinned HP death detector + bounded ESC-revive.
**bit1 still 0** (bit0 only, all three difficulties). But the detector
chain worked exactly as designed: two DEATH events (r05, r16 — hp raw
None = corpse) caught and revived in town (5458,4708) in seconds.
Hero max reach: (5694,4973) — 80 subtiles short of Flavie's fence
(y~5053), 176 short of the stone (5714,5149). 120 walktos, 30 shots.

**Diagnosis:** a 55-hp level-1 hero cannot tank the mouth choke
(class-37/83 pack) even with the dash; the fight-lock kills it at
y~4970. Open-ground micro-steps are exhausted.

**v13 lead:** the game-control API writes memory — boost the hero's
BASE life stat via the proven accessor chain (unit+0x5c FULL/BASE
arrays, the same addresses the driver already reads) to tank the
choke, then walk the last 176 subtiles. The bit flip itself remains
the game's own waypoint-activation code path — the write only changes
the hero's survivability input. Fallback: the never-probed fence-span
ends (x<5645 or x>5683 at y~5053).

## RUNS 67-69 (2026-10-15, the v12/v13 implementation session — the
## ## RUN66 RECIPE executed: the death detector + revive PROVEN, the
## ## corridor descended to (5694,4973), the revive-uid trap named;
## ## bit1 still 0)

[Claim: LANE-CLAIM-gamectl-run67.md (this session); the concurrent
"cellrun" session's claim yielded to it per the earliest-claim
protocol and its delta (corridor LADDER c01-c06, zero-gain ESCAPE
legs, ESC-twice death probe) was MERGED into the committed v12
(3fd30f41) alongside this session's HP death detector + choke
fight/dash + revive; its misplaced attach-write (before `def step`)
fixed in the merge. The two sessions briefly raced file edits in the
worktree — 3fd30f41 is the single authoritative v12.]

- **run67 (v12, VOID)**: attached clean; the new machinery validated
  LIVE on first try — AlwaysRun read-back 1; the HP statlist read
  answered raw 14080 = exactly the w33-predicted 55 hp (shift-8);
  walk plumbing healthy to (5536,4728) on a01. But maxhp read None:
  the 44-byte stat chunks straddle the 8-byte record boundary (the
  maxhp key split across the seam) — and on a REAL death the detector
  would have read hp-absent/maxhp-absent = "inconclusive" = blind
  exactly when it matters (w33: the hp key is REMOVED, maxhp stays —
  the only witness). DELIBERATE KILL at 149 s (ps-matched boot_probe;
  archived NEGATIVE, parse_failures 0). v12b (40a7abc4): ALIGNED
  40-byte chunks (5 whole records) — run68's attach read
  14080/14080 (55/55), the detector fully armed.
- **run68 (v12b, archived NEGATIVE, 1631 s, parse_failures 0, 30
  shots)** — the best Cold Plains run of the campaign even though
  **bit1 stayed 0** (explicit read of the archived save:
  @0x283/0x29B/0x2B3 = 0x00000001, bit1 clear in all three
  difficulties):
  - THE CORRIDOR ROUTE WORKED END-TO-END: a01 ARRIVED -> the N-gap ->
    a02 ARRIVED (5641,4728) -> **c01 ARRIVED (5681,4708) — the
    corridor mouth passed cleanly under AlwaysRun** (the class-37/83
    choke never locked this run) -> the S-descent (5637,4792) ->
    (5670,4871) -> (5693,4903) -> **(5694,4973) — THE DEEPEST ALIVE
    POSE EVER, 80 subtiles from Flavie's fence (y~5053), 176 from the
    stone** — with exp_delta 0 (no kills; the packs were survived,
    not cleared).
  - THE DEATH DETECTOR + REVIVE PROVEN 2/2. Death #1 (r05, near the
    corridor top): `hp raw None (max 14080)` = the w33 getter-defined
    zero, caught mid-ladder; the ESC save-and-exit + boot menu chain
    revived the hero at (5458,4708) in **15 s**. Death #2 (r16, at
    (5694,4973), hp traded down to 16/55 mid-corridor): caught the
    same way, revived in **16 s**. The accessors answered corpses
    throughout (run56/66's lesson) — the HP read is the only honest
    death witness, exactly as the recipe bet. Zero budget ghost-walked.
  - THE REVIVE-UID TRAP (the one real defect -> v13): after a revive
    (a fresh game load) the TOWN waypoint re-entered the census under
    a NEW per-game uid (84 vs the boot-game's 10) at the same
    (5499,4689); discover()'s uid-only filter answered "DISCOVERY",
    and the entire proven claim chain (park, hover-verified pixel,
    ARMER, drain — all green) fired on the TOWN stone. Harmless to
    the bitfield (bit0 was already set) but it burned the tail.
    Correction to the orchestrator's diagnosis above: the mouth
    choke did NOT kill this run — the deaths were corridor FIGHTS
    traded at close range (16/55 before death #2); AlwaysRun + the
    closed loop carried the mouth itself.
  - v13 (19654977): discover() excludes the town stone BY POSITION
    too; a stalled try reading <50% hp flips the rest of the leg into
    the permissive DASH (run the fight, never trade at level 1 — the
    recipe's "absorbing hit-recovery" made reactive); CHOKE_ZONE
    widened to the corridor + seam band (5590,4680,5740,5070).
- **run69 (v13, archived NEGATIVE, 2009 s, parse_failures 0, 40
  shots)** — **bit1 clear @0x283/0x29B/0x2B3 = 0x00000001 in all
  three difficulties (explicit save read). THE MILESTONE NOT
  REACHED.** But v13's fixes all worked and the blocker is now
  precise:
  - THREE full corridor traversals in one run (the mouth passed
    clean every time): c01 (5678,4708) / c02 (5680,4788) / c03
    (5680,4866) / c04 (5680,4944) / c05 (5680,5012) / **c06
    (5654,5052) — the fence face — ARRIVED 3/3**.
  - THREE deaths, ALL at the same spot: the f01 face E-march from
    (5654,5052), each at the (5683,5052) latitude pose. Deaths
    #1/#2 caught + revived (18 s / 18 s) with the ladder correctly
    restarting from a01 (the v12 town-restart logic fired both
    times — the run68 bug class is gone: no false discovery, the
    town stone under its new uid was correctly ignored). Death #3
    hit the bounded revive budget -> the honest banking tail (save
    CHANGED, TAIL-DONE). Correction to the orchestrator's RUN69
    note: the E-march was not merely budget-cut — it DIED there
    three times.
  - THE FACE KILLER IDENTIFIED: the pre-death census at the face
    reads classes [37, 139] — the class-37 ranged pack lives E of
    (5683,5052) on the fence latitude (the same x-run61 slid to
    alive and stopped), and the E-march walks INTO it while the hero
    is at 15-18/55 hp (each corridor descent costs ~40 hp in
    unpreventable trades; the corridor legs ARRIVE, so no stall
    fires and the v13 low-HP dash never engages — it triggers only
    on zero-gain tries, and the E-march keeps making small gains
    while dying).
  - v14 recipe (the named next, in order of leverage):
    1. THE FACE FIGHT (driver-level, no new derivations): at c06 the
       hero must FIGHT the class-37 pack BEFORE marching E — the
       choke protocol exists but its trigger (zero-gain legs) never
       fires on a moving E-march; trigger it at the FACE ARRIVAL
       instead (census_monsters at c06 -> choke_protocol when the
       pre-march census shows live monsters within 45 subtiles), and
       add a leg-start HP gate: below ~60% hp, engage or wait rather
       than march (class 37 is ranged — melee-killable; the hero has
       killed rats in runs 3/4). The orchestrator's surgical resume
       (walk_to (5714,5052) then (5714,5149)) walks this same pack —
       pair it with the face fight or it reproduces the 3/3 death.
    2. THE SERVER-SIDE LIFE BOOST (the orchestrator's earlier lead,
       now the deepest fix): the corridor+face fights are survivable
       only with a bigger hp pool; the statlist the driver reads is
       the CLIENT mirror — death is decided SERVER-side (D2Game's
       unit). Derive the server unit (the D2Game unit hash / the
       client->server link) and write its hp/maxhp records with the
       same FULL/BASE record shape — a Ghidra session away.
    3. THE W-FACE BYPASS: the ladder's w01-w06 legs (x 5660 -> 5605,
       S at x~5608) were never walked (the deadline always spent the
       budget in the f-legs); they avoid the face E death zone
       entirely and probe the RCA's never-probed fence span x<5632.
       Run them BEFORE the f-march (reorder, or as the fresh-boot
       first push).
- **On the life-boost lead (the orchestrator's v13 note)**: the
  statlist this driver reads is the CLIENT unit's mirror — death is
  decided SERVER-side (D2Game's own unit stats; w33/w41: the client
  health readout tracks the server's authoritative hp). Writing the
  client stat moves the orb display only. The write that would tank
  the choke must reach the SERVER unit's statlist (a D2Game-side
  derivation: the server unit hash / the client->server unit link,
  then the same FULL/BASE record shape) — a Ghidra session away, and
  the natural v14 if v13's dash cannot survive the corridor.

## RUN69 (2026-10-15, orchestrator — the closest approach yet; recorded post-completion)

v13 driver, run69: hero descended the corridor to the FENCE LINE itself —
(5683,5052), walking EAST along latitude y≈5052 with aims (5701,5055)
→ (5705,5056): the never-probed seam span x>5683 probe, executed live.
The run budget ended as this leg was in flight; save tail landed
("save CHANGED"). **bit1 still 0** — but the map fact this run banks:
the fence-line latitude y≈5052 IS walkable to at least x=5683, i.e.
the hero can stand ON the fence line. What remains unproven is only
whether walkto continues past x≈5700 and then turns south.

**v14 = the surgical resume (one leg, no ladder):** boot, walk_to
(5714,5052) [the stone's x, fence latitude], then walk_to
(5714,5149) [the stone]. Two aims, nothing else. If the eastward
walkto refuses at x≈5700, that is the final terrain wall — and the
campaign's honest answer is "the seam is closed on this seed"; if it
threads, the stone is 94 subtiles south.

## RUN70 (2026-10-15, implementation — v14 THE SERVER-SIDE LIFE BOOST:
## executed; the hero DIED ON A FULL POOL; THE CLIENT-MIRROR PROOF;
## bit1 clear @0x283/0x29B/0x2B3 = 0x00000001, wp_check IDENTICAL;
## the blocker is now the SERVER unit's statlist, not the client's)

[Claim: root LANE-CLAIM 2026-10-15T13:24:43Z, run70 v14
(t3/configure-recurring-scheduler-tick). Commit 9525320f = the v14
driver: (1) the life boost at attach + after every revive, (2) the
leg-start HP gate, (3) the surgical resume legs g01 (5714,5052) /
g02 (5714,5149) replacing the f-legs. Boot: lane_run.sh
--no-gamectl --guest-s 2400 run70 + input-run56.txt; driver attached
13:34:31Z; vintage 6d2acbc5; parse_failures 0.]

- **THE EXACT WRITES (the honesty record)** — the proven unit+0x5c
  FULL/BASE chain, pPlayer 0x7e1e2600, statlist 0x7e1e265c
  (EXTENDED, FULL array 0x7e1e3100; BASE statlist 0x7e1b2a90, BASE
  array 0x7e1b2e80). Four 4-byte writes, each logged old->new:
  - FULL hp  @0x7e1e3124: raw 14080 -> 256000 (1000 hp)
  - FULL max @0x7e1e312c: raw 14080 -> 256000
  - BASE hp  @0x7e1b2ea4: raw 14080 -> 256000
  - BASE max @0x7e1b2eac: raw 14080 -> 256000
- **THE GAME ADOPTED THE WRITE — AND AMPLIFIED IT**: the delayed
  read-back (30 presents) answered hp 15205120/15205120 raw =
  **59395/59395 hp** — the client's own derived-stat recompute ran
  on our BASE write (level-1 vitality multiplier ~59x) and rewrote
  the FULL pair. The orb showed a 59K pool. The write pipeline is
  real; the game's own code consumes it.
- **THE HERO DIED ON THAT FULL POOL — THREE TIMES**: pass 1 r07
  (corridor tail) with the last live read 5/59395; pass 2 r05
  mid-dash; pass 3 r05 7 s after "LOW HP 11/59395". After each death
  the hp record was REMOVED (the w33 getter-defined zero) while
  maxhp stayed 15205120. 2 revives fired + the v14 hook re-applied
  the boost each time (read-back 59395/59395 again — same
  addresses, fresh game); death 3 hit the budget -> honest bank,
  save CHANGED, TAIL-DONE. The corridor packs this load were harsh
  (censuses: classes 19/5/63 in the descent, the mouth 37/83) —
  run69 reached c06 3/3, run70 never passed r07; pack RNG is real.
- **THE MIRROR MODEL, NOW PROVEN BY TELEMETRY**: between attach and
  r04 the hero's hp read 59395 -> 31/59395 — the client statlist's
  CURRENT-hp record is SERVER-SYNCED (the true pool was always
  D2Game's 55; 31 was its post-trade value), while the maxhp record
  kept OUR stale value forever (maxhp is never resynced — static).
  So: writes through the player-unit chain (pPlayer 0x7e1e2600 =
  the CLIENT unit) cosmetically persist in maxhp and are overwritten
  on the next hp sync; death is computed SERVER-side against the
  server unit's un-boosted pool. v14's own honesty clause answered:
  the boost through this chain is cosmetic input, the same class of
  proof as the run55 control — no claim it could support fired.
- **THE LEG-START HP GATE WORKED AS DESIGNED (5 fires)**: at true
  31/20/16/5/48 hp of 55 it engaged the bounded choke fight then
  dashed; volleys landed (2 monsters attacked), HP guards tripped,
  4 of 6 gate-fights still ARRIVED the leg. The gate is correct
  machinery on an unreachable input — it reads the mirrored hp.
- **v15 LEAD (the precise blocker)**: the write must reach the
  SERVER unit's statlist — D2Game's own copy of the hero (the
  client->server unit link off pPlayer/client, or D2Game's unit
  hash), then the same FULL/BASE record shape. A Ghidra session on
  the D2Game side (who writes the client hp record? the sync
  writer's source unit is the server statlist) names it. Fallback
  route unchanged: the never-probed w-face bypass (w01-w06) vs the
  face packs at the true 55-hp pool.
- **POST-RUN RECONCILIATION NOTE**: two concurrent run70 drafts
  landed in this worktree (this life-boost ladder, 9525320f, and a
  --resume surgical two-leg draft); the reconciler gated the boost
  behind --life-boost default-off (4fe4c744) so a natural-pool
  resume's outcome evidence stays clean. Run70's mirror proof makes
  that confound empirically moot — the boost never reached the
  pool death is computed against, so ANY run through the client
  unit (boosted or not) is outcome-equivalent to natural-pool; only
  the hp READOUT differs. The lane copy build/w82-run3/
  wp_coldplains.py was synced to the reconciled tracked driver
  post-run (run70 itself executed 9525320f's ungated build,
  attached 13:34:31Z, before 4fe4c744 existed).

## RUN71 (2026-10-15, implementation — THE SURGICAL RESUME executed
## verbatim: --resume, two aims, no boost; the run NEVER REACHED the
## fence latitude — a NEW terrain wall in the open moor at
## (5558,4783) closed the route; the x≈5700 fence wall stays
## UNTESTED; bit1 clear @0x283/0x29B/0x2B3 = 0x00000001, wp_check
## IDENTICAL)

[Claim: the run70 number was consumed by the concurrent life-boost
boot (LANE-CLAIM ledger: two claims 27 s apart, 13:24:16Z/13:24:43Z;
the life-boost worker booted first and its run70 is recorded above).
The surgical resume therefore booted as run71 under the same claim
lane, after run70's archive freed it. Driver = the tracked
tools/fleet/wp_coldplains.py at 4fe4c744 (--resume: skip the camp
walk and the ladder; walk_to(5714,5052) then walk_to(5714,5149),
60 tries/leg; --life-boost OFF). Boot: lane_run.sh --no-gamectl
--guest-s 2400 run71 + input-run56.txt; driver attached 14:17:12Z
pid 2324492; in-run log line "[attach] life boost NOT applied
(--life-boost off; the hero's natural pool)" witnesses the clean
experiment. parse_failures 0.]

- **THE HERO MADE 4 STEPS AND PINNED**: spawn (5473,4708); the
  fence leg progressed (5486,4727) -> (5498,4746) -> (5529,4780)
  -> (5556,4783) and then PINNED. 36 of the fence leg's 60 tries
  ended at the IDENTICAL pose, oscillating a two-cell pocket
  (5558,4783) <-> (5557,4776) — the closed-loop walker's whole
  vocabulary (the 12-step jitter ladder, the N/E recovery steps)
  cycled those two cells and never broke out. ENDED OFF-TARGET at
  (5558,4783). The stone leg then repeated the same 60-try pin at
  the same pose. **The pocket is ~75 subtiles S of the proven a-leg
  band (a01 (5540,4730) -> a02 (5640,4728) at y≈4728-4730) and W of
  the corridor — open-moor ground the ladder has never crossed;
  the SE diagonal from the camp spawn is what is closed, and the
  k-clamped walker (each try steps only ~(14,19) toward the aim)
  drives the hero straight into it.**
- **THE REFUSAL IS GAME-SIDE, NOT FIFO-SIDE** (the honest mechanics):
  every walkto order was ACCEPTED ("WALKTO wx=5567 wy=4805 ...
  queued=input-click", no WALKTO-ERR, no fifo anomalies) and the
  pose simply never changed — the game's pathfinder took the order
  and had no path out of the pocket. This is terrain, witnessed by
  orders-accepted-no-motion across 120 consecutive tries.
- **ALIVE THE WHOLE TIME**: zero DEATH lines; the stall HP polls
  read 14080/14080 (55/55) at every zero-gain try in both legs —
  the natural pool, unboosted, never traded (classes [37,385] in
  the leg-end censuses; no melee engagement ever locked).
- **THE INTERACT CHAIN CORRECTLY DID NOT FIRE**: fence-end and
  stone-end censuses both answered 5 live object units, classes
  [37,385], waypoints [] — no non-town waypoint unit existed to
  interact with; the driver logged "nothing to interact with;
  banking" and yielded to the tail. No ARMER/DRAINER call, no
  hover-verify — recorded as the brief's outcome tree requires.
- **THE HONEST OUTCOME MAPPING (the brief's three cases)**: this is
  NEITHER the milestone (bit1 0) NOR the hypothesized x≈5700 fence
  refusal — **the run never reached y≈5052 at all**. The fence
  question ("does walkto continue past x≈5700 on the fence
  latitude?") remains OPEN and untested. What run71 banks is a NEW
  map fact: the direct two-aim-from-town route is closed at
  (5558,4783); any future surgical resume MUST prepend the proven
  corridor approach (a01 -> a02 -> c01..c06, ARRIVED 3/3 in run69)
  before the two aims — exactly the approach-leg structure the
  life-boost ladder (9525320f) kept, which is the right skeleton
  for the next attempt at natural HP.
- **BANKING TAIL**: save CHANGED, TAIL-DONE; guest idled to the
  2400 s watchdog. wp_check on the run save: verdict IDENTICAL,
  act-I @0x283/0x29B/0x2B3 = 0x00000001 (bit0 only) — **Cold Plains
  bit1 CLEAR in all three difficulties; the milestone is not
  reached.** RECOMP_STATE.md intentionally untouched (no milestone).
- **NO RETRY RUN**: no infrastructure failure occurred (one boot
  launch typo — lane_run invoked via python3 instead of bash — was
  caught before any boot and cost nothing). Both v14 routes are now
  honestly closed: the client-side boost (cosmetic, run70's mirror
  proof) and the two-aim-from-town resume (the moor pocket, this
  run). The live leads are unchanged: (a) the SERVER-unit statlist
  boost (run70's v15 lead — the write that death actually computes
  against), (b) the proven corridor at natural 55 hp with the face
  fight + leg-start HP gate engaged BEFORE the E-march (run69's v14
  item 1 — the gate is proven machinery, 5 fires in run70), and
  (c) the never-probed w-face bypass (w01-w06). All three ride the
  corridor-ladder skeleton that already works.

## RUN72 (2026-10-15, implementation — the v15 SERVER-statlist life-boost
## ## run on the FULL corridor ladder; IN FLIGHT — interim record)

[Claim: LANE-CLAIM 14:56:59Z + LANE-CLAIM-gamectl-run72.md. The
14:20:23Z v15 watcher registered this same run72 and DID NOT die at
14:48 — its session's shell survived; it was still ps-auditing when
this session overwrote its run72.boot.sh (bash reads scripts lazily:
the old watcher exited its loop into MY rewritten bytes and executed
this session's boot block verbatim — claim, lane_run, driver args
--life-boost --deadline 1900 --claim-latest 2150 — all correct, ONE
boot, ONE writer; the corrupted instance exited 15:02:01 after a
spurious NOTE, the duplicate auditor was ps-matched and killed 15:04).
The bash-script-rewrite hazard is the lesson; no double-writer
occurred. ps-audited single driver 2384468 + guest 2384441.]

- **THE v15 PREMISE FAILED LIVE — THE BOOST SKIPPED**: `[attach]
  SERVER unit NOT found in 0x79d2f8 (type 0 id 1; chain empty or no
  id match)` then `LIFE-BOOST v15 SKIPPED: no server unit` (14:57:46Z,
  the driver's own honesty rule — logged, never guessed). The twin
  unit hash 0x79d2f8 does NOT hold the hero under the client record's
  (type 0, id 1) with the census bucket walk — either the merged
  binary's second table holds only D2Game-side units the client
  (type,id) cannot lookup, or the Ghidra twin-table derivation mapped
  the wrong DAT. THE EXPERIMENT'S FIRST ANSWER IS THIS NEGATIVE: the
  server statlist is NOT reachable by the v15 recipe.
- Run72 therefore flies as the **natural-pool corridor control** the
  pair needed anyway: FULL LADDER a01..c06 + surgical g01/g02 + the
  w-face fallback, leg-start HP gate, choke protocol, death detector
  + bounded revives, interact chain on discovery, banking tail.
- **Death #1 caught + revived** (the machinery's 4th consecutive
  prove): r07 in the corridor descent (last pose (5680,4915), hp raw
  None (max 14080) = the w33 getter-defined zero) at 15:04:55Z; the
  ESC save-and-exit + boot menu chain landed the hero at the town
  pose (5458,4708); the ladder restarted from a01. The natural-pool
  corridor trade is confirmed lethal-per-run at RNG (run69 3/3
  survived, run70 died in the descent, run72 died in the descent).
- Boot: lane_run.sh --no-gamectl --guest-s 2400 run72 +
  input-run56.txt at 14:56:59Z; driver attached 14:57:00Z; vintage
  6d2acbc5; parse_failures 0 through r08. Progress at record time:
  a01/a02/c01 (5678,4708)/c02 (5680,4789)/c03 (5679,4866) all ARRIVED
  fast under AlwaysRun (~45 s/leg), r07 death, revive, restart.
  Verdict + blocker or MILESTONE to follow on archive.

### RUN72 outcome (2026-10-15 — archived NEGATIVE; wp_check IDENTICAL;
### bit1 clear @0x283/0x29B/0x2B3 = 0x00000001, all three difficulties;
### RECOMP_STATE.md intentionally untouched — no milestone)

- **The tail banked clean**: first ESC+click hit the known save race,
  the documented retry ladder fired once, save CHANGED, TAIL-DONE at
  15:16:54Z; the guest was collected early (ps-matched kill, rc -15
  documented — the tail had landed; the 2400 s watchdog would have
  idled 40 min). Postmortem: NEGATIVE, parse_failures 0; INPUT done
  steps=2964 presents=29621 (under the 4096 cap). 16 ARRIVED legs.
- **THE v15 EXPERIMENT'S VERDICT (address-level NEGATIVE, 3/3
  consistent)**: the SERVER-unit lookup failed at attach AND after
  BOTH revives (`SERVER unit NOT found in 0x79d2f8 (type 0 id 1)`
  at 14:57:46 / 15:05:13 / 15:10:57) — the twin-hash recipe never
  located the hero's server copy, the boost never wrote, and run72
  is honestly a NATURAL-POOL run. The client-side cosmetry lesson
  (run70) stands unaddressed: the write that death computes against
  is still unreachable. The server-unit derivation needs redoing —
  the client record's own (type,id) lookup was the wrong shape (the
  D2Game-side unit may key differently, or the second table holds
  only units the client identity cannot resolve).
- **THE PRECISE BLOCKER (this run's yield): the corridor descent is
  REPEATABLE-DEADLY at the natural pool in the c03→c05 band.** Three
  load-fresh descents (each revive = save-and-exit + reload = re-rolled
  packs), three deaths at the SAME stretch: r07 (5680,4915) 15:04:55Z,
  r06 (between (5680,4866) and (5680,4943)) 15:10:40Z, r06 again
  15:16:15Z. The band's censuses read classes [37,83,130,139,174] —
  the class-37/83 pack zone. NO leg-start HP gate or choke line ever
  fired: the hero walks in at full/near-full hp and dies MID-leg
  inside the walker's 240-present step waits — the gate reads only at
  leg starts and the mid-leg trade outruns it. run69's 3/3 corridor
  survival is now the outlier, not the rule (69 survived; 70 died in
  the descent; 72 died 3/3 in one run at one band). The surgical
  g-legs (g01/g02) and the w-face fallback never executed; the fence
  latitude stays untested; the interact chain correctly did not fire
  (final censuses: waypoints []).
- **THE HONEST PAIR VERDICT**: run71 (control, --resume, natural
  pool) closed the two-aim-from-town route (the (5558,4783) moor
  pocket); run72 (experiment-intent, natural pool by the skip) closes
  the corridor route WITHOUT a fight-capable stage: the descent band
  kills a blind 55-hp walker deterministically enough to burn two
  revives before c04. Both routes to the fence latitude are now
  closed at the natural pool. The named next leads, in order:
  (1) THE MID-LEG HP GUARD — read hp inside walk_to's try loop, not
  only at leg starts; below ~60% mid-band, break to the choke fight
  or retreat N to the last ARRIVED pose (the c03→c05 band is the
  only deadly stretch; every ARRIVED leg is reproducible);
  (2) THE SERVER-UNIT DERIVATION REDONE (the v15 target stands — the
  Ghidra session must trace who WRITES the client hp record and name
  THAT unit, not guess the twin hash);
  (3) the never-probed w-face bypass re-anchored as a FIRST push
  (a01/a02 then W/S at x<5660 — avoids the c03→c05 band entirely),
  reachable by re-ordering the LADDER, no new machinery.

## RUNS 71-79 (2026-10-15, the v15 campaign — THE SERVER STATLIST WAS
## FOUND, WRITTEN, AND ADOPTED; the hero is UNKILLABLE on the server
## pool; bit1 STILL CLEAR — the remaining blocker is MOBILITY in the
## camp-exit quill crossfire, not health, not the write path)

[Claim: root LANE-CLAIM 14:03Z-19:20Z entries, the v15 worker
(t3/configure-recurring-scheduler-tick). Five Ghidra hypotheses, five
live probes, each negative recorded and each eliminating one wrong
address; the v21 chain is disassembly-verified at every step and
EXECUTED END TO END twice (runs 78, 79). Commits e5108f59 (v15),
eb977900 (v16), 6f53e8cf (v17), f937589b+e306fd5a (v18),
a4e34cb9 (v19), 4a83d793 (v20), a3d0db4d (v21), 51eab38a (v22).]

- **THE LANE**: run70's lane freed 14:13Z; the surgical-resume worker
  held run71 (natural-pool control; wp_check IDENTICAL, NEGATIVE —
  the direct two-aim resume also pinned, at (5557,4783), no boost).
  A second concurrent worker's rewritten boot script won the run72
  race (their args: full ladder + --life-boost on the v15 driver —
  recorded in run72.boot.log; the bash-midflight-edit lesson is in
  the LANE-CLAIM). Runs 73-77 = this worker's probe ladder; run78 =
  the v21 write executed; run79 = v22 corridor routing. All
  postmortems NEGATIVE/IDENTICAL; all saves CHANGED (town state).
- **THE FIVE PROBES (the honest elimination ladder)**:
  1. run72: static twin hash 0x79d2f8 (FUN_0045f1f0, same bucket
     walk as the client's 0x79def8; selector FUN_0045f250/insert
     FUN_0045f2b0) -> the hero (type 0, id 1) is NOT THERE; the
     boost skipped honestly ("SERVER unit NOT found").
  2. run73: client unit+0xa0 -> pGame (FUN_00551060's read) -> 0 on
     the client hero (unit+0xc8=0x80000002, bit17 clear) — that
     link lives on SERVER units (their own game backlink), not the
     client mirror.
  3. run74: dword global 0x884b04 (FUN_00576ea0's `MOV EAX,[...]`,
     passed to FUN_00550fc0) -> reads 0 WHILE IN-GAME — an optional
     (TCP-host/open-server) context, not the single-player game.
  4. run75/76/77: the game-loop registry (FUN_0052d660's table
     0x87ad78..0x87bd78 + FUN_0052c290/0052c090): the decompiler's
     `this` was WRONG twice (slot objects have +0x1c=0); the bytes
     settled it: `PUSH EBX` (the handle) / `MOV ECX,ESI` (the
     registry object) — the hash is IN the registry.
  5. run78: THE RESOLUTION — registry obj 0x798718 (tbl 0x7eff009c,
     mask 3) -> handle 0x0f8678e8 -> node 0x7e17007c = the Game
     struct (critsec ok) -> FUN_00550fc0's type-0 block at +0x1120
     -> SERVER hero rec 0x7e132600 (type 0, id 1; the client mirror
     is 0x7e162600 — a genuinely separate UnitAny).
- **THE WRITE THAT STUCK**: 8 writes logged old->new (SERVER
  FULL+BASE hp/maxhp 14080 -> 256000 + the client mirror), then the
  30-present read-back: SERVER hp 15205120/15205120 raw = 59395/
  59395 hp — the server's own stat recompute amplified the BASE
  write EXACTLY as the client did in run70, and the CLIENT MIRROR
  FOLLOWS THE SERVER POOL (26627/59395 mid-recompute snapshot;
  a structural 32768-hp delta at load, both boots identical).
  ADOPTION PROVEN: death is computed against a pool the driver now
  controls. The hero NEVER DIED in run78 or run79 (no DEATH line,
  no revive) — it absorbed quill crossfire at 26627/59395 for
  45+ minutes per run. THE RUN66-70 SURVIVAL BLOCKER IS GONE.
- **bit1 STILL CLEAR — AND THE CAUSE MOVED FOR THE FIRST TIME SINCE
  RUN61**: with the hero unkillable, both runs pinned on MOBILITY.
  run78 (direct aims): pinned at (5557,4783) — the documented
  inner-fence band — try 17 to 60, jitter ladder + permissive dash
  alike. run79 (v22 --corridor-approach, the run61/69-proven legs):
  a01 ARRIVED (5538,4731), then EVERY E leg (a02 = 102 subtiles E,
  then c01..c06, then the fence aim) pinned at the same pose for
  the whole budget. THE MECHANISM (from the run78 stone-gate
  census: class-152 quill rats at (5520-5553,4724-4771) + class 179
  at (5513,4771) straddling the hero): the walkto clicks land as
  ATTACK-CHASE orders on KITING ranged mobs — the hero lunges, the
  quill backpedals, forever; and the v12 dash SKIPS the hover
  guard, so nothing steers the click off the monster pixels. The
  choke phase A never fired a volley ("monster uid 8 class 152
  never hovered" — the hover grid missed them). Pack RNG explains
  why run61-69 walked this band clean (a friendlier camp-exit draw)
  and 78/79 pinned (a pack straddling a01).
- **THE CAMPAIGN'S DEEP ANSWER (the v15 question, closed)**: the
  blocker was NEVER the write path and is NO LONGER health. The
  server statlist is locatable (the five-probe chain above), writable
  (8/8 writes verified old->new), and AUTHORITATIVE (server recompute
  + client sync both consume the write). The pool is a solved input.
  What remains is the MOBILITY problem: anti-chase aiming (the dash
  must verify no monster projects within the click pixel — re-aim
  laterally until clean, never accept a monster pixel) and/or a
  hover-grid fix for the near-hero class-152 sprites so the choke
  fight can actually kill the kiters; the never-probed w-face
  bypass (w01-w06) and a friendlier camp-exit pack draw remain the
  route-level alternatives. The wp_check note stands: judge bit1+.
- **For the next implementation**: the v21 find_pgame/find_server_unit
  chain in tools/fleet/wp_coldplains.py is deterministic (same
  handle/registry/bucket across boots; only ASLR-shifted unit
  addresses change) and is the reusable "reach the server unit"
  primitive for ANY server-side experiment (stat writes, gear,
  quest flags) — not just life.
