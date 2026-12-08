# RESEARCH: bot frameworks to self-drive the live client (2026-10-13)

User request: find existing bot scripts that can walk the character
through the game, so bug-finding does not depend on the manual
control.fifo click-loop (the waypoint campaign's bottleneck).

## The candidate: D2BS / kolbot / SoloPlay (blizzhackers)

- d2bs core (C++, DLL injected into Game.exe) — github blizzhackers/d2bs
- D2Bot# manager (C#/.NET 4.0) — kolton/d2bot-with-kolbot
- kolbot JS script library — blizzhackers/kolbot (trunk)
- **kolbot-SoloPlay** — blizzhackers/kolbot-SoloPlay: auto-PLAY (not
  just item-farming): levels any class 1–99 questing through the game.
  Explicitly legacy-D2 only (no D2R) — our game.

Version support: per-patch builds; **1.13c/d and 1.14d are supported**
(FAQ pins version matching; 1.14d install guides exist; Project D2 ran
d2bs on 1.14d until 2021). 1.14b — our live install — is NOT a known
d2bs target. Path: the repo's own 1.14d patchers
(D2Patch_114d.exe/LODPatch_114d.exe from the reference pack) applied to
a COPY of the live install.

What it gives us: PathFinder over the game's collision maps (read from
memory — the exact capability whose absence made the camp-interior
navigation negative 6 times), waypoint travel, questing flow Acts I–V,
town/portals/merc management, and a watchable end-to-end gameplay
generator for the bug-hunting lane.

License/terms: free, open source, explicitly educational, "meant to be
used offline or on private servers"; single-player offline use is the
intended case. GPL-family — use as an EXTERNAL tool driving the game;
never vendor its code into this repo. Record repo + commit as
attribution.

## Integration plan (the bot lane)

1. COPY the live wine prefix + install to a new lane prefix (never
   touch the retained 1.14b reference install — §9). Apply the 1.14d
   patcher inside the copy; confirm the game boots.
2. Install d2bs core; run it STANDALONE (its own script entry) if
   possible to avoid the .NET/WinForms manager under Wine; fall back to
   winetricks dotnet40 + D2Bot# only if standalone entry is not
   practical.
3. Point SoloPlay/kolbot at the existing test character; our screenshot
   + checksum harness keeps sampling while the bot plays. Crashes,
   stuck states, and visual anomalies become bug reports in
   docs/fleet/status/.
4. Purity rule: the bot lane is for INTEGRATION bug-hunting only. The
   differential corpus environment stays injection-free (it already
   is). Note in any bug report whether d2bs was injected (inline hooks
   perturb timing).
5. Attribution: d2bs/kolbot repos + commit hash recorded here and in
   any doc that cites bot-produced evidence.

## Fallback (if Wine injection fights us)

Lift the IDEA, not the code: implement pathfinding in our own driver
from the collision map (d2bs's PathFinder demonstrates the data
location approach), issuing clicks through our existing control.fifo —
keeps the ordinary-input channel pure but costs us a pathing
implementation.

## Relation to the waypoint campaign

Kolbot's waypoint lib would likely solve the camp-interior navigation
immediately, but the documented manual-lane fixes (RUN3_SESSION.md's
three options) stay on the books: the bot lane and the manual lane
answer different questions (bug-hunting throughput vs ordinary-input
fidelity).

## Bot-lane stand-up progress (2026-10-13)

Step 1 DONE: build/bot-lane/sandbox/ = the reflink copy of the run11
sandbox (1.9 GB, 15 install files + the save). Game.exe present; its
sha256/size recorded for the pre/post-patch comparison. Step 2 NEXT:
run D2Patch_114d.exe (from the reference pack) inside wine against the
copy, then verify Game.exe's version metadata moved to 1.14d. Step 3:
install d2bs core + a SoloPlay starter script; Step 4: the first
bug-hunting session.

## ENVIRONMENT FINDING (2026-10-13): no wine on m1box — the primary bot route is infeasible

The live client runs under the project's OWN loader (boot_probe: a
native Linux PE host with a minimal user32/gdi HLE — stderr shows
"d2r-user32: StretchBlt..."), NOT wine. There is no wine binary on the
machine. Consequences: (1) D2Patch_114d.exe (a Windows GUI patcher)
cannot run; (2) d2bs's injection model (a Windows DLL + window/message
host) cannot attach to the boot_probe-hosted game. The d2bs/kolbot
route is INFEASIBLE here. The FALLBACK is promoted: implement our own
collision-map pathfinder (the moor ds1/dt1 tile data +
build/impl-walkfix's decoder machinery) driving control.fifo clicks —
the waypoint campaign's option (a/c). The bot-lane sandbox copy
(build/bot-lane/sandbox) remains for any future wine-capable host.

## Pathfinder derivation scoping (2026-10-13, next-session work)

The machinery exists: build/impl-walkfix/walkscan.py decodes
townN1.ds1 (the camp stamp, 57x41 cells) into per-cell walkability
(grid.json: percell/anchor models x fy5fx/fx5fy flag placements);
townmap.py composes the stamps; matcher.py renders for template
matching. THE TASK: reconcile the ds1/stamp coordinate spaces with the
run frames' world cells (the objects' cells already exceed the single
stamp's grid — the composite origin offset is the first thing to pin),
then A* over the walkable mask from the hero's run9-end cell to the
waypoint arch's cell, projected via the calibrated (16,8) px/cell.
Sized as a dedicated session (~2-4 h), not a residual tick.

## PATHFINDER DERIVED (2026-10-13, implementation sub-agent): the fallback lane executed — the camp interior is routed, input-run12 authored

The promoted fallback (our own collision-map pathfinder over the moor
ds1/dt1 tile data + build/impl-walkfix's decoders, driving
control.fifo-scripted clicks) is DELIVERED as `build/w82-run3/
input-run12.txt` (the run9/11 prefix + the anchored camp-interior march
+ the scripted save-and-exit tail). Full derivation, the embedded
script, and the boot command: docs/fleet/RUN3_SESSION.md §RUN12.
Offline artifacts: build/impl-walkfix/route-run12/.

Result highlights:

- **The composite origin offset is PINNED** (the scoping note's first
  unknown): the game's automap overlay draws at HALF the world
  projection — (8,4) px/cell, proven by the 415-px fence diamond = 52
  decoded cells. Chamfer-fitting the townN1 wall-cell lines onto the
  run frames' automap line pixels gives stamp->screen offsets to
  +-2 px on six frames (58-map-f11 (176,66); 61-wp-f12 (186,56);
  55-map-w10 (215,-42); 28-map-w01 (-48,-26); run10/11 ext-A
  (-90,-39)/(-83,-38); trimmed means 0.96-2.25 px, direct convention
  beats mirror). The "objects exceed the stamp grid" worry dissolves:
  ds1 object coords are subtile units ((144,51) = cell (28.8,10.2)).
- **Endpoint + validation**: the prefix endpoint is stamp cell
  (72.1,7.4); chaining run11's scripted 4-click march from it predicts
  the run11 ext-A hero landing at (66.2,4.8) — the frame agrees within
  +-1 cell, so the click projection (16,8) px/cell from the (400,278)
  feet anchor is proven end-to-end on this exact route class.
- **A\*** over percell/fy5fx (all four models route; percell/fy5fx
  shortest): the gate notch (47,17) -> arch base (26,15) in 21 cells
  (the interior row-17 corridor + NW hook), rendered over the mask, the
  iso tile render, and three run frames — the line threads the visible
  fence gap in each.
- **Waypoint arch cell**: no town stamp carries any Waypoint object id
  (all 16 Objects.txt waypoint ids checked against the nine ds1 object
  tables) — the arch is DRLG-placed. Decode+evidence triangulate the
  base to the style-5 blocked pair (24-25,14-15), 4.8 cells SW of the
  campfire (the run4 note's "SW, by Gheed's wagon"); the script clicks a
  +-1.5-cell spread there and takes ext-arch-map.
- RUN12 distinguishes the two remaining hypotheses (navigation vs a
  never-spawned waypoint object): ext-gate-map/ext-mid-map/ext-arch-map
  show whether the hero HOLDS the interior along the stamped cells.

Exact boot command (from the repo root, machine idle):

    cd /home/anders/.t3/worktrees/d2-recomp/t3code-0a611284 && W82_GUEST_S=300 python3 build/w82-run3/run3.py run12 build/w82-run3/input-run12.txt

Afterwards: manifest rc/elapsed; fit the three ext automap shots
(route-run12/fit_lines.py); check the .d2s waypoint block 0x1a9..0x1fa;
walkshot run12-after-save for the scripted tail. The script is
data-only (152 command lines, grammar-checked against boot_probe's
input_load; 4165 presents ~ 208 s); no runtime/probe/runner code
touched; the retained 1.14b reference install untouched.
